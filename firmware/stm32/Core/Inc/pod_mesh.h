#pragma once

#include "pod_protocol.h"

#ifdef __cplusplus
extern "C" {
#endif

// Mesh of radio pods. Every packet that a pod hears tells it which neighbour leads to the sender. If the way is
// known, a packet goes from pod to pod and each one confirms it to the one before. If it is not, the pods around
// are asked, first nearby, then further away. The pod sees only ciphertext: a radio with a locked screen, a radio
// of strangers and a bare pod with power all help.
// Described in docs/MESH_RU.md, tried with 100 pods in tests/mesh_network_tests.cpp.
//
// On air:  1nrrrr00 | llll dddd | salt | from | to | next | via | payload | crc      (from..via and crc: 16 bits)
//   n        sender 1 or 2 of its pair
//   rrrr     how many times it may still be sent to everybody; who knows the way sends it on all the same
//   llll dddd  how many times the packet may still be sent on at all, how many times it was
//   salt     differs between two transmissions of the same bytes, so a retry travels the whole way again
//   from to  addresses: the number of the radio, 1 to 9999. A radio or a bare pod without one draws a random address
//            from 0x8000 on, so it never takes the number of somebody. to 0: whoever can read it
//   next     address of the pod that sends it on, 0: everybody
//   via      address of the pod that has sent this copy
// LoRa itself carries the length, and only frames of type 1 go on air.

#define POD_AIR_MARK 0x80U
#define POD_AIR_NODE 0x40U
#define POD_AIR_WAY 1U           // where the parts of the header begin
#define POD_AIR_SALT 2U
#define POD_AIR_FROM 3U
#define POD_AIR_TO 5U
#define POD_AIR_NEXT 7U
#define POD_AIR_VIA 9U
#define POD_AIR_HEADER 11U
#define POD_MAX_AIR (POD_AIR_HEADER + POD_MAX_PAYLOAD + POD_CRC_SIZE)  // 253 <= 255 bytes of one LoRa packet
#define POD_AIR_GOT_SIZE (POD_AIR_HEADER + 4U + POD_CRC_SIZE)  // kind, CRC of the frame, SNR it was heard with

#define POD_MESH_LIMIT 10U        // pods on the way, unless the owner sets another number
#define POD_MESH_MOST 15U         // up to so many; SOS always goes so far
#define POD_MESH_RING 1U         // the first search goes one pod further than the friend was last time, then twice as far
#define POD_MESH_REPAIR 2U       // how far a pod in the middle looks for another way
#define POD_MESH_TRIES 3U        // to one neighbour before others are asked
#define POD_MESH_SLOTS 6U
#define POD_MESH_SEEN 128U
#define POD_MESH_ROUTES 128U
#define POD_MESH_COPIES 2U       // heard from so many others: ours would add nothing
#define POD_MESH_NEAR_SNR 5      // a copy this strong comes from our own spot and counts as two
#define POD_MESH_CROWD 16U       // among so many neighbours every copy counts as two
#define POD_MESH_LOW_SNR -4      // a weaker neighbour may not hear us
#define POD_MESH_FRESH_S 300U    // so long a good way is not given up for a worse one
#define POD_MESH_WAIT_MS 100U    // the ESP32 of the addressee says "it is mine" within this time
#define POD_MESH_EXPIRES_MS 5000U
#define POD_MESH_SEEN_S 60U       // so long a packet is remembered; its salt returns much later
#define POD_MESH_QUIET 4U        // dB between the usual and the lowest power of the radio, see pod_mesh_power()
#define POD_MESH_CALL_MS 90000U  // after such a pause a pairing starts nearby again
#define POD_MESH_MEET_MS 600000U // neighbours are counted over one to two such periods
#define POD_MESH_CALM 25U        // percent of the time: with less traffic around nothing is held back
#define POD_MESH_RUSH_MS 4000U   // so much traffic above it, and searches of others are not sent on at all
// Share of the air for all transmissions of this pod, 1/10; the store allows a short burst.
#define POD_MESH_DUTY 10U
#define POD_MESH_STORE_MS 60000U

typedef struct {
    uint8_t air[POD_MAX_AIR];  // as it will go on air; the CRC and the two names are written then
    uint8_t size;       // 0: the slot is free
    uint8_t sf;
    uint8_t copies;
    bool named;         // it goes from pod to pod, we are the next one on its way
    uint8_t tries;      // how often we have sent it to the next pod without hearing "got it"
    uint16_t wire_crc;  // of the frame given to the ESP32, which names the packet by it
    uint32_t key;
    uint8_t quiet;      // dB below full power at the last transmission
    uint32_t due;
    uint32_t expires;
} pod_relay_t;

typedef struct {
    uint16_t to;    // 0: free
    uint16_t next;
    int8_t snr;
    uint8_t hops;
    uint16_t at;    // when it was shown, in seconds
    uint16_t used;
} pod_route_t;

typedef struct {
    bool on;
    uint16_t address;    // of our radio, never 0
    uint16_t friend_;    // address of the radio that our ESP32 talks to, 0: not heard yet
    uint8_t friend_hops; // pods between us
    uint8_t limit;       // how many pods our own packets may pass
    uint8_t salt;
    uint16_t sent_crc;   // the last frame of our own ESP32
    uint8_t sent_times;  // and how often it was the same
    uint16_t cast_crc;   // the same for frames to everybody: they come between the repeats of a text for the friend
    uint8_t cast_times;
    uint16_t heard_crc;  // the last frame of the friend
    uint8_t calls;       // pairing packets sent since the friend was heard
    uint32_t called_at;
    struct {
        uint16_t crc, from;
        uint8_t hops;
    } given[4];          // the last packets for anybody given to the ESP32: it will name its own one
    uint8_t given_at;
    uint8_t got[POD_AIR_GOT_SIZE];  // for a neighbour, goes on air before everything else
    bool got_ready;
    uint8_t power_quiet;  // for the packet that was written last: dB below full power
    pod_relay_t slot[POD_MESH_SLOTS];
    uint32_t seen[POD_MESH_SEEN];
    uint32_t seen_ms[POD_MESH_SEEN];  // when
    uint8_t seen_at;
    pod_route_t route[POD_MESH_ROUTES];
    uint16_t route_clock;
    uint8_t quiet[256];   // by pod_mesh_mark() of a neighbour: so much less power is enough for it, dB
    uint8_t quiet_max;
    uint8_t met_now[32];  // marks of the pods around us, a bit each
    uint8_t met_before[32];
    uint32_t met_at;
    uint32_t store_ms;
    uint32_t store_at;
    uint32_t rush_ms;     // traffic around us above the calm level
    uint32_t rush_at;
    uint32_t dice;
    uint16_t relayed;
} pod_mesh_t;

// A new address: nobody can tell that it is the same radio, and the friend has to be found again.
static inline void pod_mesh_rename(pod_mesh_t* m, uint16_t address) {
    if (!address || address == m->address) return;
    m->address = address;
    m->friend_ = 0;
    m->friend_hops = 0;
    m->calls = 0;
}

static inline void pod_mesh_init(pod_mesh_t* m, uint32_t now, uint32_t unique) {
    memset(m, 0, sizeof(*m));
    m->on = true;
    m->limit = POD_MESH_LIMIT;
    pod_mesh_rename(m, (uint16_t)(0x8000U | (unique ^ (unique >> 16U))));
    m->store_ms = POD_MESH_STORE_MS;
    m->store_at = now;
    m->rush_at = now;
    m->dice = unique;
    m->quiet_max = POD_MESH_QUIET;
}

static inline void pod_mesh_set_limit(pod_mesh_t* m, uint8_t limit) {
    m->limit = limit < 1U ? 1U : limit > POD_MESH_MOST ? POD_MESH_MOST : limit;
}

// The clock of the chip is a poor lottery, so every reading of it is mixed with all earlier ones.
static inline uint32_t pod_mesh_dice(pod_mesh_t* m, uint32_t entropy) {
    m->dice = (m->dice ^ entropy) * 2654435761U + 1U;
    return m->dice >> 8U;
}

// SX1268: explicit header, CRC, preamble 8, coding rate 4/5, 125 kHz.
static inline uint32_t pod_airtime_ms(uint16_t size, uint8_t sf) {
    const int32_t bits = 8 * (int32_t)size - 4 * (int32_t)sf + 44;
    const uint32_t blocks = bits > 0 ? ((uint32_t)bits + 4U * sf - 1U) / (4U * sf) : 0U;
    return (81U + 20U * blocks) * (1U << sf) / 500U;
}

static inline uint8_t pod_air_hops(const uint8_t* air) {
    return air[POD_AIR_WAY] & 15U;
}
static inline uint8_t pod_air_left(const uint8_t* air) {
    return air[POD_AIR_WAY] >> 4U;
}
static inline uint8_t pod_air_ring(const uint8_t* air) {
    return (air[0] >> 2U) & 15U;
}
static inline void pod_air_set_ring(uint8_t* air, unsigned ring) {
    air[0] = (uint8_t)((air[0] & (POD_AIR_MARK | POD_AIR_NODE)) | (ring << 2U));
}
static inline uint16_t pod_air_get(const uint8_t* at) {
    return (uint16_t)(at[0] | ((uint16_t)at[1] << 8U));
}
static inline uint16_t pod_air_from(const uint8_t* air) {
    return pod_air_get(air + POD_AIR_FROM);
}
static inline uint16_t pod_air_to(const uint8_t* air) {
    return pod_air_get(air + POD_AIR_TO);
}
static inline uint16_t pod_air_next(const uint8_t* air) {
    return pod_air_get(air + POD_AIR_NEXT);
}
static inline uint16_t pod_air_via(const uint8_t* air) {
    return pod_air_get(air + POD_AIR_VIA);
}
static inline void pod_air_put(uint8_t* at, uint16_t address) {
    at[0] = (uint8_t)address;
    at[1] = (uint8_t)(address >> 8U);
}
// One byte of an address for small tables; two pods with one mark only make them less exact. 0: everybody.
static inline uint8_t pod_mesh_mark(uint16_t address) {
    return address ? (uint8_t)(1U + (address ^ (address >> 8U)) % 255U) : 0U;
}

static inline void pod_put_crc(uint8_t* end, uint16_t crc) {
    end[0] = (uint8_t)(crc >> 8U);
    end[1] = (uint8_t)(crc & 0xFFU);
}
static inline uint16_t pod_get_crc(const uint8_t* end) {
    return (uint16_t)(((uint16_t)end[0] << 8U) | end[1]);
}
static inline void pod_air_seal(uint8_t* air, uint16_t size) {
    pod_put_crc(air + size - POD_CRC_SIZE, pod_crc16_ccitt(air, (size_t)(size - POD_CRC_SIZE)));
}
static inline bool pod_air_whole(const uint8_t* air, uint16_t size) {
    return size > POD_AIR_HEADER + POD_CRC_SIZE && size <= POD_MAX_AIR && (air[0] & (POD_AIR_MARK | 3U)) == POD_AIR_MARK &&
           pod_air_left(air) + pod_air_hops(air) <= POD_MESH_MOST &&
           pod_crc16_ccitt(air, (size_t)(size - POD_CRC_SIZE)) == pod_get_crc(air + size - POD_CRC_SIZE);
}

// ---- the pods around us
static inline void pod_mesh_meet(pod_mesh_t* m, uint16_t via, uint32_t now) {
    const uint8_t mark = pod_mesh_mark(via);
    if (now - m->met_at >= POD_MESH_MEET_MS) {
        memcpy(m->met_before, m->met_now, sizeof(m->met_now));
        memset(m->met_now, 0, sizeof(m->met_now));
        m->met_at = now;
    }
    m->met_now[mark >> 3U] |= (uint8_t)(1U << (mark & 7U));
}

static inline unsigned pod_mesh_neighbours(const pod_mesh_t* m) {
    unsigned n = 0;
    for (unsigned i = 0; i < 32U; ++i) {
        for (uint8_t bits = m->met_now[i] | m->met_before[i]; bits; bits &= (uint8_t)(bits - 1U)) ++n;
    }
    return n;
}

// A near neighbour hears us with less power, and the others are not disturbed. It tells with every "got it" how
// well it has heard us; we keep 10 dB above the limit of the receiver. Searches and SOS always go with full power.
static inline void pod_mesh_tune(pod_mesh_t* m, uint16_t neighbour, uint8_t used, int8_t heard, uint8_t sf) {
    int32_t quiet = used + (heard - (sf >= 9U ? -2 : 3)) / 2;
    if (quiet > used + 6) quiet = used + 6;  // step by step: anybody can say "got it" for our neighbour
    m->quiet[pod_mesh_mark(neighbour)] = (uint8_t)(quiet < 0 ? 0 : quiet > m->quiet_max ? m->quiet_max : quiet);
}
// The radio got another power, `range` dB above the lowest: what was enough for the neighbours has to be found again.
static inline void pod_mesh_power(pod_mesh_t* m, uint8_t range) {
    if (range == m->quiet_max) return;
    m->quiet_max = range;
    memset(m->quiet, 0, sizeof(m->quiet));
    for (unsigned i = 0; i < POD_MESH_SLOTS; ++i) m->slot[i].quiet = 0;
}
static inline uint8_t pod_mesh_louder(uint8_t quiet, uint8_t by) {
    return quiet > by ? (uint8_t)(quiet - by) : 0U;
}

// Every packet on air, also our own and those that nobody could read.
static inline void pod_mesh_noise(pod_mesh_t* m, uint32_t airtime_ms, uint32_t now) {
    const uint32_t calm = (now - m->rush_at) / 100U * POD_MESH_CALM;
    m->rush_at += (now - m->rush_at) / 100U * 100U;
    m->rush_ms = (calm > m->rush_ms ? 0U : m->rush_ms - calm) + airtime_ms;
    if (m->rush_ms > POD_MESH_RUSH_MS) m->rush_ms = POD_MESH_RUSH_MS;
}

// ---- the ways that packets have shown us
static inline pod_route_t* pod_route_find(pod_mesh_t* m, uint16_t to) {
    for (unsigned i = 0; to && i < POD_MESH_ROUTES; ++i) {
        if (m->route[i].to == to) return &m->route[i];
    }
    return NULL;
}

static inline uint16_t pod_route_next(pod_mesh_t* m, uint16_t to) {
    pod_route_t* r = pod_route_find(m, to);
    if (!r) return 0;
    r->used = ++m->route_clock;
    return r->next;
}

static inline void pod_route_forget(pod_mesh_t* m, uint16_t to) {
    pod_route_t* r = pod_route_find(m, to);
    if (r) r->to = 0;
}

// A sure neighbour beats a doubtful one, then the shorter way wins. `copy`: another copy of a packet that has
// already shown a way.
static inline void pod_route_learn(pod_mesh_t* m, const uint8_t* air, int8_t snr, bool copy, uint32_t now) {
    const uint16_t to = pod_air_from(air), at = (uint16_t)(now >> 10U);
    const uint16_t via = pod_air_via(air);
    const uint8_t hops = pod_air_hops(air);
    if (!to || !via || to == m->address) return;
    pod_route_t* r = pod_route_find(m, to);
    if (r) {
        if (copy && hops > r->hops + 1U) return;  // it has gone through us: that way would lead back to us
        const bool sure = snr >= POD_MESH_LOW_SNR, was_sure = r->snr >= POD_MESH_LOW_SNR;
        const bool better = sure != was_sure ? sure : hops < r->hops || (hops == r->hops && !copy);
        if (!better && (copy || (uint16_t)(at - r->at) < POD_MESH_FRESH_S)) return;
    }
    if (!r) {  // the free or the longest unused one
        for (unsigned i = 0; i < POD_MESH_ROUTES && !(r && !r->to); ++i) {
            pod_route_t* other = &m->route[i];
            if (other->to && other->to == m->friend_) continue;  // a crowd of strangers must not hide it
            if (!r || !other->to || (uint16_t)(m->route_clock - other->used) > (uint16_t)(m->route_clock - r->used)) r = other;
        }
    }
    r->to = to;
    r->next = via;
    r->snr = snr;
    r->hops = hops;
    r->at = at;
    r->used = ++m->route_clock;
}

// ---- packets
// Names one transmission. It covers the content: a forged packet with a copied salt cannot make the
// others skip the real one. What changes on the way is left out.
static inline uint32_t pod_mesh_key(const uint8_t* air, uint16_t size) {
    uint32_t hash = 2166136261U;  // FNV-1a
    for (uint16_t i = 0U; i < size - POD_CRC_SIZE; ++i) {
        if (i == POD_AIR_WAY || (i >= POD_AIR_NEXT && i < POD_AIR_HEADER)) continue;
        hash = (hash ^ (i ? air[i] : (uint8_t)(air[i] & POD_AIR_NODE))) * 16777619U;
    }
    return hash ? hash : 1U;
}

static inline bool pod_mesh_seen(const pod_mesh_t* m, uint32_t key, uint32_t now) {
    for (unsigned i = 0; i < POD_MESH_SEEN; ++i) {
        if (m->seen[i] == key && now - m->seen_ms[i] <= POD_MESH_SEEN_S * 1000U) return true;
    }
    return false;
}

static inline void pod_mesh_remember(pod_mesh_t* m, uint32_t key, uint32_t now) {
    m->seen[m->seen_at] = key;
    m->seen_ms[m->seen_at] = now;
    m->seen_at = (uint8_t)((m->seen_at + 1U) % POD_MESH_SEEN);
}

// How long the next pod may take to say "got it" after we have started to send. Two pods that have spoiled each
// other's packet must not meet again, so the random part grows with every try.
static inline uint32_t pod_mesh_patience_ms(uint16_t size, uint8_t sf, uint8_t tries, uint32_t entropy) {
    return pod_airtime_ms(size, sf) + 2U * pod_airtime_ms(POD_AIR_GOT_SIZE, sf) + 20U + entropy % (100U << tries);
}

// The pause after a foreign packet: the more traffic, the more pods wait for the same moment.
static inline uint32_t pod_mesh_window_ms(const pod_mesh_t* m) {
    return 181U + m->rush_ms / 8U;
}

// Among many: the slower one hears the faster and keeps quiet. A neighbour at the edge covers the most new
// ground and speaks first, but one that hardly hears the sender comes last. The more there are, the longer
// they draw lots.
static inline uint32_t pod_mesh_delay_ms(int8_t snr, uint8_t sf, unsigned neighbours, uint32_t entropy) {
    const uint32_t slot = sf >= 9U ? 50U : 13U;  // a preamble and the time to notice it
    const uint32_t slots = neighbours < 8U ? 8U : neighbours > 64U ? 64U : neighbours;
    const int32_t over = snr - POD_MESH_LOW_SNR;
    const uint32_t near = over < 0 || over > 16 ? 16U : (uint32_t)over;
    return slot * (slots * near / 16U + entropy % (slots / 2U));
}

static inline void pod_mesh_drop(pod_mesh_t* m, uint16_t wire_crc) {
    for (unsigned i = 0; i < POD_MESH_SLOTS; ++i) {
        if (m->slot[i].wire_crc == wire_crc) m->slot[i].size = 0;
    }
}

// The ESP32 could read this packet: nobody else needs it, and its sender is the friend.
static inline void pod_mesh_taken(pod_mesh_t* m, uint16_t wire_crc) {
    pod_mesh_drop(m, wire_crc);
    for (unsigned k = 1; k <= 4U; ++k) {  // the newest first: a radio that was restarted repeats the packet from a new address
        const unsigned i = (m->given_at + 4U - k) % 4U;
        if (!m->given[i].from || m->given[i].crc != wire_crc) continue;
        m->friend_ = m->given[i].from;
        m->friend_hops = m->given[i].hops;
        m->heard_crc = wire_crc;
        m->calls = 0;
        break;
    }
}

// Keeps a packet that has to go on air later. Returns NULL if there is no room.
static inline pod_relay_t* pod_mesh_keep(pod_mesh_t* m, const uint8_t* air, uint16_t size, uint8_t sf, uint16_t wire_crc,
                                         uint8_t tries, uint32_t now, uint32_t delay) {
    for (unsigned i = 0; i < POD_MESH_SLOTS; ++i) {
        pod_relay_t* s = &m->slot[i];
        if (s->size) continue;
        memcpy(s->air, air, size);
        s->size = (uint8_t)size;
        s->sf = sf;
        s->copies = 0;
        s->named = pod_air_next(air) != 0U;
        s->tries = tries;
        s->wire_crc = wire_crc;
        s->key = pod_mesh_key(air, size);
        s->due = now + delay;
        s->expires = now + POD_MESH_EXPIRES_MS;
        return s;
    }
    return NULL;
}

// Turns a checked frame of the ESP32 into an air packet of our own. Returns its size.
static inline uint8_t pod_mesh_wrap(pod_mesh_t* m, const uint8_t* frame, uint16_t size, uint8_t sf, uint32_t now,
                                    uint32_t entropy, uint8_t air[POD_MAX_AIR]) {
    const uint16_t crc = pod_get_crc(frame + size - POD_CRC_SIZE);
    const uint8_t kind = frame[POD_HEADER_SIZE];
    const bool sos = kind == POD_ENV_SOS, call = kind == POD_ENV_PAIR_PACKET, group = kind == POD_ENV_GROUP;
    const bool hail = kind == POD_ENV_HAIL && size >= POD_HEADER_SIZE + 3U + POD_CRC_SIZE;
    const uint16_t whom = hail ? pod_air_get(frame + POD_HEADER_SIZE + 1U) : m->friend_;
    uint16_t* last = sos || group || hail ? &m->cast_crc : &m->sent_crc;
    uint8_t* again = sos || group || hail ? &m->cast_times : &m->sent_times;
    *again = crc == *last ? (uint8_t)(*again + 1U) : 0U;
    *last = crc;
    if (*again) {
        pod_mesh_drop(m, crc);
        if (!call && !group && !sos) pod_route_forget(m, whom);  // no receipt came: the way is broken, look for another one
    }
    unsigned times = *again;
    if (call) {  // its packets differ, so they are counted
        if (now - m->called_at > POD_MESH_CALL_MS) m->calls = 0;
        m->called_at = now;
        times = m->calls < 4U ? m->calls++ : 4U;
    }
    // After two failures the friend may have got another address: whoever can read the packet shall answer. A
    // pairing sends two packets at once, so it waits for four.
    const uint16_t to = sos || group || (!hail && times > (call ? 3U : 1U)) ? 0U : whom;
    const uint16_t next = pod_route_next(m, to);
    const unsigned ring = (POD_MESH_RING + (hail ? 0U : m->friend_hops)) << (times > 4U ? 4U : times);
    const bool everywhere = (!call && times > 1U && m->rush_ms <= POD_MESH_RUSH_MS / 2U);
    air[0] = (uint8_t)(POD_AIR_MARK | (frame[2] == 2U ? POD_AIR_NODE : 0U));
    pod_air_set_ring(air, sos || group || everywhere || ring > POD_MESH_MOST ? POD_MESH_MOST : ring);
    air[POD_AIR_WAY] = (uint8_t)((sos ? POD_MESH_MOST : m->limit) << 4U);
    air[POD_AIR_SALT] = ++m->salt;
    pod_air_put(air + POD_AIR_FROM, m->address);
    pod_air_put(air + POD_AIR_TO, to);
    pod_air_put(air + POD_AIR_NEXT, next);
    pod_air_put(air + POD_AIR_VIA, m->address);
    size = (uint16_t)(size - POD_HEADER_SIZE - POD_CRC_SIZE);
    memcpy(air + POD_AIR_HEADER, frame + POD_HEADER_SIZE, size);
    size = (uint16_t)(size + POD_AIR_HEADER + POD_CRC_SIZE);
    pod_air_seal(air, size);
    pod_mesh_remember(m, pod_mesh_key(air, size), now);  // our own packet coming back is not news
    m->power_quiet = m->quiet[pod_mesh_mark(next)];
    pod_relay_t* s = next ? pod_mesh_keep(m, air, size, sf, crc, 1U, now, pod_mesh_patience_ms(size, sf, 0, pod_mesh_dice(m, entropy)))
                          : NULL;
    if (s) s->quiet = m->power_quiet;
    return (uint8_t)size;
}

// The reverse: checks an air packet and restores the frame for the ESP32. Returns its size, 0 if invalid.
static inline uint16_t pod_mesh_unwrap(const uint8_t* air, uint16_t size, uint8_t frame[POD_MAX_FRAME]) {
    if (!pod_air_whole(air, size)) return 0;
    size = (uint16_t)(size - POD_AIR_HEADER - POD_CRC_SIZE);
    frame[0] = POD_FRAME_SOF;
    frame[1] = POD_FRAME_VER;
    frame[2] = (air[0] & POD_AIR_NODE) ? 2U : 1U;
    frame[3] = 1U;
    frame[4] = (uint8_t)size;
    frame[5] = 0U;
    memcpy(frame + POD_HEADER_SIZE, air + POD_AIR_HEADER, size);
    size = (uint16_t)(size + POD_HEADER_SIZE);
    pod_put_crc(frame + size, pod_crc16_ccitt(frame + 1U, (size_t)(size - 1U)));
    size = (uint16_t)(size + POD_CRC_SIZE);
    return pod_air_valid(frame, size) ? size : 0U;
}

static inline void pod_mesh_say_got(pod_mesh_t* m, const uint8_t* air, uint16_t crc, int8_t snr) {
    memset(m->got, 0, sizeof(m->got));  // no addresses: it is only for the neighbour
    m->got[0] = POD_AIR_MARK;
    m->got[POD_AIR_SALT] = air[POD_AIR_SALT];
    pod_air_put(m->got + POD_AIR_NEXT, pod_air_via(air));
    pod_air_put(m->got + POD_AIR_VIA, m->address);
    m->got[POD_AIR_HEADER] = POD_AIR_GOT;
    pod_put_crc(m->got + POD_AIR_HEADER + 1U, crc);
    m->got[POD_AIR_HEADER + 3U] = (uint8_t)snr;
    pod_air_seal(m->got, POD_AIR_GOT_SIZE);
    m->got_ready = true;
}

// Takes an air packet. Returns the size of the frame for the ESP32, or 0 if there is nothing for it.
static inline uint16_t pod_mesh_receive(pod_mesh_t* m, const uint8_t* air, uint16_t size, uint8_t sf, int8_t snr,
                                        uint32_t now, uint32_t entropy, uint8_t frame[POD_MAX_FRAME]) {
    if (size == POD_AIR_GOT_SIZE && air[POD_AIR_HEADER] == POD_AIR_GOT && pod_air_whole(air, size)) {
        pod_mesh_meet(m, pod_air_via(air), now);
        for (unsigned i = 0; i < POD_MESH_SLOTS && pod_air_next(air) == m->address; ++i) {
            pod_relay_t* s = &m->slot[i];
            if (!s->size || !s->tries || s->air[POD_AIR_SALT] != air[POD_AIR_SALT] || s->wire_crc != pod_get_crc(air + POD_AIR_HEADER + 1U)) continue;
            pod_mesh_tune(m, pod_air_via(air), s->quiet, (int8_t)air[POD_AIR_HEADER + 3U], sf);
            s->size = 0;
        }
        return 0;
    }
    const uint16_t frame_size = pod_mesh_unwrap(air, size, frame);
    if (!frame_size) return 0;
    pod_mesh_meet(m, pod_air_via(air), now);
    const uint32_t key = pod_mesh_key(air, size);
    const uint16_t crc = pod_get_crc(frame + frame_size - POD_CRC_SIZE), from = pod_air_from(air), to = pod_air_to(air);
    const bool to_all = !pod_air_next(air), to_us = pod_air_next(air) == m->address;
    const unsigned neighbours = pod_mesh_neighbours(m);
    for (unsigned i = 0; i < POD_MESH_SLOTS; ++i) {
        pod_relay_t* s = &m->slot[i];
        // The receipt comes back: its message has arrived, even if we did not hear "got it".
        if (air[POD_AIR_HEADER] == POD_ENV_SECURE_ACK && s->air[POD_AIR_HEADER] == POD_ENV_SECURE_DATA && from == pod_air_to(s->air) &&
            to == pod_air_from(s->air)) s->size = 0;
        if (!s->size || s->key != key) continue;
        if (s->named) {
            if (s->tries && pod_air_hops(air) > pod_air_hops(s->air)) s->size = 0;  // the next pod has sent it on
        } else {
            s->copies = (uint8_t)(s->copies + (snr > POD_MESH_NEAR_SNR || neighbours > POD_MESH_CROWD ? 2U : 1U));
            if (s->copies >= POD_MESH_COPIES) s->size = 0;
        }
    }
    if (pod_mesh_seen(m, key, now)) {
        pod_route_learn(m, air, snr, true, now);
        if (to_us) pod_mesh_say_got(m, air, crc, snr);  // the neighbour did not hear us the first time
        return 0;
    }
    const bool sos = air[POD_AIR_HEADER] == POD_ENV_SOS, group = air[POD_AIR_HEADER] == POD_ENV_GROUP,
               from_friend = from && from == m->friend_ && !sos && !group;
    const bool ours = to == m->address || (!to && from_friend);
    if (from_friend && crc == m->heard_crc) {
        pod_route_forget(m, from);  // a retry: our receipt got lost on this way
    } else {
        pod_route_learn(m, air, snr, false, now);
    }

    entropy = pod_mesh_dice(m, entropy);
    const bool held = to_all && !sos && pod_mesh_dice(m, entropy) % POD_MESH_RUSH_MS < m->rush_ms;
    pod_relay_t* kept = NULL;
    const bool wanted = to_us || (to_all && !held && (pod_air_ring(air) || pod_route_find(m, to)));
    if (!ours && m->on && pod_air_left(air) && wanted) {
        kept = pod_mesh_keep(m, air, size, sf, crc, 0, now,
                             to_us ? pod_airtime_ms(POD_AIR_GOT_SIZE, sf) + entropy % 16U
                                   : (to ? 0U : POD_MESH_WAIT_MS) + pod_mesh_delay_ms(snr, sf, neighbours, entropy));
        if (kept) {
            kept->air[POD_AIR_WAY] = (uint8_t)(air[POD_AIR_WAY] - 16U + 1U);
            if (pod_air_ring(air)) pod_air_set_ring(kept->air, pod_air_ring(air) - 1U);
        }
    }
    if (to_us && (ours || kept)) pod_mesh_say_got(m, air, crc, snr);
    if (to_all || ours || kept) pod_mesh_remember(m, key, now);  // the rest may still need us
    if (!ours && to) return 0;                              // the ESP32 cannot read the packets of other pairs
    m->given[m->given_at].crc = crc;
    m->given[m->given_at].from = from;
    m->given[m->given_at].hops = pod_air_hops(air);
    m->given_at = (uint8_t)((m->given_at + 1U) % 4U);
    return frame_size;
}

static inline void pod_mesh_earn(pod_mesh_t* m, uint32_t now) {
    const uint32_t earned = (now - m->store_at) / POD_MESH_DUTY;
    m->store_at += earned * POD_MESH_DUTY;
    m->store_ms = earned > POD_MESH_STORE_MS - m->store_ms ? POD_MESH_STORE_MS : m->store_ms + earned;
}

// Our own packets are never refused, but they use up the time for the packets of others.
static inline void pod_mesh_spend(pod_mesh_t* m, uint32_t airtime_ms) {
    m->store_ms = airtime_ms > m->store_ms ? 0U : m->store_ms - airtime_ms;
}

// The kept packet that should go on air now, or NULL.
static inline pod_relay_t* pod_mesh_due(pod_mesh_t* m, uint8_t sf, uint32_t now) {
    pod_relay_t* first = NULL;
    pod_mesh_earn(m, now);
    for (unsigned i = 0; i < POD_MESH_SLOTS; ++i) {
        pod_relay_t* s = &m->slot[i];
        if (!s->size) continue;
        // Its sender has given up waiting, or the pod now speaks at another speed that nobody there hears.
        if ((!m->on && !s->tries) || (int32_t)(now - s->expires) >= 0 || (s->sf != sf && (int32_t)(now - s->due) >= 0)) {
            s->size = 0;
            continue;
        }
        if ((int32_t)(now - s->due) < 0 || pod_airtime_ms(s->size, sf) > m->store_ms) continue;
        if (!first || (int32_t)(s->due - first->due) < 0) first = s;
    }
    return first;
}

// Writes what goes on air now. If the way is known, the packet names the next pod and stays here until that one
// says "got it", also if it came to us as a search. If the next one keeps silent, the pods around are asked.
static inline uint8_t pod_mesh_forward(pod_mesh_t* m, pod_relay_t* s, uint32_t now, uint32_t entropy, uint8_t air[POD_MAX_AIR]) {
    const uint8_t size = s->size;
    const uint16_t to = pod_air_to(s->air);
    if (s->tries >= POD_MESH_TRIES) pod_route_forget(m, to);
    const uint16_t next = pod_route_next(m, to);
    const uint8_t mark = pod_mesh_mark(next);
    if (s->named && !next) pod_air_set_ring(s->air, POD_MESH_REPAIR);
    pod_air_put(s->air + POD_AIR_NEXT, next);
    pod_air_put(s->air + POD_AIR_VIA, m->address);
    memcpy(air, s->air, size);
    pod_air_seal(air, size);
    if (s->tries) m->quiet[mark] = pod_mesh_louder(m->quiet[mark], s->tries >= POD_MESH_TRIES - 1U ? 255U : m->quiet[mark] > 12U ? m->quiet[mark] / 2U : 6U);  // not heard, or we did not hear the answer
    m->power_quiet = s->quiet = m->quiet[mark];                          // mark 0, everybody: always full power
    if (next) {
        s->named = true;
        ++s->tries;
        s->due = now + pod_mesh_patience_ms(size, s->sf, (uint8_t)(s->tries - 1U), pod_mesh_dice(m, entropy)) + (s->tries - 1U) * m->rush_ms / 16U;
    } else {
        s->size = 0;
    }
    return size;
}

#ifdef __cplusplus
}
#endif
