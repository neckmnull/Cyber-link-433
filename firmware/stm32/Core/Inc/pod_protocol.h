#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

// Pure C frame filter and SRP v2 Smart Radio Pod protocol shared between STM32
// E22-400MBH-SC firmware and host unit tests. Blocks UART noise and ROM boot
// text from ever entering the 433 MHz transmitter, and handles local pod
// capability/config envelopes without transmitting them over the air.

#define POD_FRAME_SOF 0xA5U
#define POD_FRAME_VER 1U
#define POD_HEADER_SIZE 6U
#define POD_CRC_SIZE 2U
// 6 + 240 + 2 = 248 bytes <= 255-byte LoRa SX1268 hard packet limit.
#define POD_MAX_PAYLOAD 240U
#define POD_MAX_FRAME (POD_HEADER_SIZE + POD_MAX_PAYLOAD + POD_CRC_SIZE)

// First byte inside Type::Data (1) payloads reserved for RED<->BLACK SRP v2 control.
#define POD_ENV_SECURE_DATA 0xE1U
#define POD_ENV_SECURE_ACK 0xE2U
#define POD_ENV_PAIR_PACKET 0xE3U
#define POD_ENV_GET_CAPS 0xE4U
#define POD_ENV_CAPS_RESP 0xE5U
#define POD_ENV_CONFIG 0xE6U
#define POD_ENV_SOS 0xE7U
#define POD_ENV_SOUND 0xE8U
#define POD_ENV_RELAY 0xE9U  // 1: send on the packets of others, 0: do not
#define POD_ENV_TAKEN 0xEAU  // the ESP32 could read the packet with this CRC
#define POD_ENV_GROUP 0xEDU    // for several radios at once, see group.h
#define POD_ENV_REAR 0xEEU     // battery, texts on their way, new texts: for the screen on the back, 255 = unknown
#define POD_ENV_HAIL 0xEFU     // for the radio with the number in its first two bytes, see people.h
#define POD_ENV_ADDRESS 0xEBU  // of our radio in the mesh, drawn by the ESP32, and how many pods its packets may pass
#define POD_AIR_GOT 0xECU    // only between pods: "I have the frame with this CRC"

#define POD_FLAG_RSSI_SNR 0x01U
#define POD_FLAG_FREQ_CTRL 0x02U
#define POD_FLAG_PWR_CTRL 0x04U
#define POD_FLAG_SF_CTRL 0x08U
#define POD_FLAG_ORDERED_TX 0x10U
#define POD_FLAG_SOS_TX 0x20U  // one local notification when the SF7 copy starts

#define POD_FLAG_SOUND 0x40U   // the pod has a buzzer
#define POD_FLAG_MESH 0x80U    // the last bytes of the name carry the state of the mesh

#define POD_KNOWS_GROUPS 1U    // frames with POD_ENV_GROUP go to everybody
#define POD_KNOWS_REAR 2U      // shows on its screen what POD_ENV_REAR tells
#define POD_KNOWS_HAILS 4U     // sends POD_ENV_HAIL to the number in it
#define POD_CAPS_PAYLOAD_SIZE 29U
#define POD_CONFIG_PAYLOAD_SIZE 7U
#define POD_SOUND_PAYLOAD_SIZE 5U  // kind, tone in Hz, length in ms
#define POD_RELAY_PAYLOAD_SIZE 2U
#define POD_TAKEN_PAYLOAD_SIZE 3U
#define POD_ADDRESS_PAYLOAD_SIZE 4U

typedef struct {
    uint16_t mtu;
    uint32_t air_bps;
    uint32_t freq_hz;
    int8_t power_dbm;
    int8_t last_rssi;
    int8_t last_snr;
    uint8_t flags;
    char name[11];
    uint8_t hops;      // how many radios sent on the last packet
    uint8_t load;      // how crowded the air is, 0..7
    bool relay;        // this pod sends on the packets of others
    uint16_t relayed;  // how many it has sent on
} pod_caps_t;

typedef struct {
    uint8_t buf[2U * POD_MAX_FRAME];
    uint16_t len;
    uint32_t bad_frames;
    uint32_t dropped_noise_bytes;
} pod_filter_t;

typedef enum {
    POD_ACTION_NONE = 0,
    POD_ACTION_RF_TX = 1,
    POD_ACTION_LOCAL_GET_CAPS = 2,
    POD_ACTION_LOCAL_CONFIG = 3,
    POD_ACTION_LOCAL_SOUND = 4,
    POD_ACTION_LOCAL_RELAY = 5,
    POD_ACTION_LOCAL_TAKEN = 6,
    POD_ACTION_LOCAL_ADDRESS = 7,
    POD_ACTION_LOCAL_REAR = 8
} pod_action_t;

typedef struct {
    pod_action_t action;
    uint8_t node;
    uint8_t raw_frame[POD_MAX_FRAME];
    uint16_t raw_len;
    uint32_t cfg_freq_hz;
    int8_t cfg_power_dbm;
    uint8_t cfg_sf;
    uint16_t tone_hz;
    uint16_t tone_ms;
    bool relay;
    uint16_t taken_crc;
    uint16_t address;
    uint8_t limit;
    uint8_t rear[3];
} pod_event_t;

static inline uint16_t pod_crc16_ccitt(const uint8_t* data, size_t size) {
    uint16_t crc = 0xFFFFU;
    for (size_t i = 0; i < size; ++i) {
        crc ^= (uint16_t)((uint16_t)data[i] << 8U);
        for (int bit = 0; bit < 8; ++bit) {
            crc = (uint16_t)((crc & 0x8000U) ? ((crc << 1U) ^ 0x1021U) : (crc << 1U));
        }
    }
    return crc;
}

static inline void pod_filter_init(pod_filter_t* f) {
    memset(f, 0, sizeof(*f));
}

static inline void pod_filter_consume_prefix(pod_filter_t* f, uint16_t count) {
    if (count >= f->len) {
        f->len = 0;
        return;
    }
    memmove(f->buf, f->buf + count, (size_t)(f->len - count));
    f->len = (uint16_t)(f->len - count);
}

static inline void pod_filter_push(pod_filter_t* f, const uint8_t* data, size_t size) {
    for (size_t i = 0; i < size; ++i) {
        if (f->len >= sizeof(f->buf)) {
            pod_filter_consume_prefix(f, 1U);
            f->dropped_noise_bytes++;
        }
        f->buf[f->len++] = data[i];
    }
}

static inline bool pod_header_valid(const uint8_t* h, uint16_t* out_payload_len) {
    if (h[0] != POD_FRAME_SOF || h[1] != POD_FRAME_VER) return false;
    if (h[2] < 1U || h[2] > 2U) return false;
    if (h[3] < 1U || h[3] > 3U) return false;
    const uint16_t payload_len = (uint16_t)((uint16_t)h[4] | ((uint16_t)h[5] << 8U));
    if (payload_len > POD_MAX_PAYLOAD) return false;
    *out_payload_len = payload_len;
    return true;
}

// Accept exactly one complete air frame. Never feed a stream of untrusted bytes to the UART decoder.
static inline bool pod_air_valid(const uint8_t* p, size_t n) {
    uint16_t len = 0;
    if (n < POD_HEADER_SIZE + POD_CRC_SIZE || !pod_header_valid(p, &len) ||
        n != POD_HEADER_SIZE + len + POD_CRC_SIZE) return false;
    if (len && p[POD_HEADER_SIZE] >= POD_ENV_GET_CAPS && p[POD_HEADER_SIZE] <= POD_ENV_CONFIG) return false;
    if (len && p[POD_HEADER_SIZE] >= POD_ENV_SOUND && p[POD_HEADER_SIZE] <= POD_AIR_GOT) return false;
    if (len && p[POD_HEADER_SIZE] == POD_ENV_REAR) return false;
    return pod_crc16_ccitt(p + 1, n - 3) == (uint16_t)(((uint16_t)p[n - 2] << 8) | p[n - 1]);
}

typedef struct {
    bool waiting;
    uint32_t until;
} pod_backoff_t;

static inline bool pod_can_send(pod_backoff_t* b, bool receiving, uint32_t now, uint32_t entropy, uint32_t window) {
    if (receiving) {
        b->waiting = true;
        b->until = now + 25U + entropy % window;
        return false;
    }
    if (b->waiting && (int32_t)(now - b->until) < 0) return false;
    b->waiting = false;
    return true;
}

// Extracts the next valid CRC-verified 0xA5 frame from the buffer.
// Sliding resync ensures a stray 0xA5 in noise never swallows a following real frame.
static inline bool pod_filter_next(pod_filter_t* f, pod_event_t* out) {
    memset(out, 0, sizeof(*out));
    while (f->len > 0U) {
        if (f->buf[0] != POD_FRAME_SOF) {
            uint16_t skip = 0U;
            while (skip < f->len && f->buf[skip] != POD_FRAME_SOF) skip++;
            f->dropped_noise_bytes += skip;
            pod_filter_consume_prefix(f, skip);
            continue;
        }
        if (f->len < POD_HEADER_SIZE) return false;
        uint16_t payload_len = 0U;
        if (!pod_header_valid(f->buf, &payload_len)) {
            f->bad_frames++;
            f->dropped_noise_bytes++;
            pod_filter_consume_prefix(f, 1U);
            continue;
        }
        const uint16_t total_len = (uint16_t)(POD_HEADER_SIZE + payload_len + POD_CRC_SIZE);
        if (f->len < total_len) return false;

        const uint16_t actual_crc = pod_crc16_ccitt(f->buf + 1U, (size_t)(POD_HEADER_SIZE - 1U + payload_len));
        const uint16_t rx_crc = (uint16_t)(((uint16_t)f->buf[total_len - 2U] << 8U) | f->buf[total_len - 1U]);
        if (actual_crc != rx_crc) {
            f->bad_frames++;
            f->dropped_noise_bytes++;
            pod_filter_consume_prefix(f, 1U);
            continue;
        }

        out->node = f->buf[2];
        out->raw_len = total_len;
        memcpy(out->raw_frame, f->buf, total_len);
        const uint8_t type = f->buf[3];
        const uint8_t* payload = f->buf + POD_HEADER_SIZE;

        if (type == 1U && payload_len >= 1U && payload[0] == POD_ENV_GET_CAPS) {
            out->action = POD_ACTION_LOCAL_GET_CAPS;
        } else if (type == 1U && payload_len == POD_CONFIG_PAYLOAD_SIZE && payload[0] == POD_ENV_CONFIG) {
            out->action = POD_ACTION_LOCAL_CONFIG;
            out->cfg_freq_hz = (uint32_t)payload[1] | ((uint32_t)payload[2] << 8U) |
                               ((uint32_t)payload[3] << 16U) | ((uint32_t)payload[4] << 24U);
            out->cfg_power_dbm = (int8_t)payload[5];
            out->cfg_sf = payload[6];
        } else if (type == 1U && payload_len == POD_SOUND_PAYLOAD_SIZE && payload[0] == POD_ENV_SOUND) {
            out->action = POD_ACTION_LOCAL_SOUND;
            out->tone_hz = (uint16_t)(payload[1] | ((uint16_t)payload[2] << 8U));
            out->tone_ms = (uint16_t)(payload[3] | ((uint16_t)payload[4] << 8U));
        } else if (type == 1U && payload_len == POD_RELAY_PAYLOAD_SIZE && payload[0] == POD_ENV_RELAY) {
            out->action = POD_ACTION_LOCAL_RELAY;
            out->relay = payload[1] != 0U;
        } else if (type == 1U && payload_len == POD_TAKEN_PAYLOAD_SIZE && payload[0] == POD_ENV_TAKEN) {
            out->action = POD_ACTION_LOCAL_TAKEN;
            out->taken_crc = (uint16_t)(payload[1] | ((uint16_t)payload[2] << 8U));
        } else if (type == 1U && payload_len == POD_ADDRESS_PAYLOAD_SIZE && payload[0] == POD_ENV_ADDRESS) {
            out->action = POD_ACTION_LOCAL_ADDRESS;
            out->address = (uint16_t)(payload[1] | ((uint16_t)payload[2] << 8U));
            out->limit = payload[3];
        } else if (type == 1U && payload_len == 4U && payload[0] == POD_ENV_REAR) {
            out->action = POD_ACTION_LOCAL_REAR;
            memcpy(out->rear, payload + 1U, sizeof(out->rear));
        } else if (type == 1U && payload_len >= 1U && (payload[0] == POD_ENV_CONFIG || payload[0] == POD_ENV_REAR ||
                   (payload[0] >= POD_ENV_SOUND && payload[0] <= POD_AIR_GOT))) {
            out->action = POD_ACTION_NONE;  // a command of another version must never go on air
        } else if (type == 1U && payload_len) {
            out->action = POD_ACTION_RF_TX;
        }

        pod_filter_consume_prefix(f, total_len);
        return true;
    }
    return false;
}

static inline bool pod_next_idle(pod_filter_t* f, pod_event_t* out, bool transmitting) {
    return !transmitting && pod_filter_next(f, out);
}

static inline uint16_t pod_encode_caps_response(uint8_t node, const pod_caps_t* caps, uint8_t out_frame[POD_MAX_FRAME]) {
    uint8_t payload[POD_CAPS_PAYLOAD_SIZE];
    memset(payload, 0, sizeof(payload));
    payload[0] = POD_ENV_CAPS_RESP;
    payload[1] = (uint8_t)(caps->mtu & 0xFFU);
    payload[2] = (uint8_t)((caps->mtu >> 8U) & 0xFFU);
    payload[3] = (uint8_t)(caps->air_bps & 0xFFU);
    payload[4] = (uint8_t)((caps->air_bps >> 8U) & 0xFFU);
    payload[5] = (uint8_t)((caps->air_bps >> 16U) & 0xFFU);
    payload[6] = (uint8_t)((caps->air_bps >> 24U) & 0xFFU);
    payload[7] = (uint8_t)(caps->freq_hz & 0xFFU);
    payload[8] = (uint8_t)((caps->freq_hz >> 8U) & 0xFFU);
    payload[9] = (uint8_t)((caps->freq_hz >> 16U) & 0xFFU);
    payload[10] = (uint8_t)((caps->freq_hz >> 24U) & 0xFFU);
    payload[11] = (uint8_t)caps->power_dbm;
    payload[12] = (uint8_t)caps->last_rssi;
    payload[13] = (uint8_t)caps->last_snr;
    payload[14] = caps->flags;
    memcpy(payload + 15U, caps->name, 10U);
    payload[25] = (caps->flags & POD_FLAG_MESH) ? POD_KNOWS_GROUPS | POD_KNOWS_REAR | POD_KNOWS_HAILS : 0U;  // otherwise the zero that ends the name
    payload[26] = (uint8_t)((caps->relay ? 0x80U : 0U) | ((caps->load & 7U) << 4U) | (caps->hops & 15U));
    payload[27] = (uint8_t)(caps->relayed & 0xFFU);
    payload[28] = (uint8_t)(caps->relayed >> 8U);

    out_frame[0] = POD_FRAME_SOF;
    out_frame[1] = POD_FRAME_VER;
    out_frame[2] = (node == 2U) ? 2U : 1U;
    out_frame[3] = 1U;  // Type::Data carrying 0xE5 SRP v2 capability passport
    out_frame[4] = (uint8_t)(POD_CAPS_PAYLOAD_SIZE & 0xFFU);
    out_frame[5] = 0U;
    memcpy(out_frame + POD_HEADER_SIZE, payload, POD_CAPS_PAYLOAD_SIZE);
    const uint16_t crc = pod_crc16_ccitt(out_frame + 1U, POD_HEADER_SIZE - 1U + POD_CAPS_PAYLOAD_SIZE);
    out_frame[POD_HEADER_SIZE + POD_CAPS_PAYLOAD_SIZE] = (uint8_t)((crc >> 8U) & 0xFFU);
    out_frame[POD_HEADER_SIZE + POD_CAPS_PAYLOAD_SIZE + 1U] = (uint8_t)(crc & 0xFFU);
    return (uint16_t)(POD_HEADER_SIZE + POD_CAPS_PAYLOAD_SIZE + POD_CRC_SIZE);
}

#ifdef __cplusplus
}
#endif
