#include "radio_hal.h"

#include <algorithm>
#include <cstring>
#include <utility>

namespace radio_hal {
namespace {

constexpr uint8_t kiss_fend = 0xC0;
constexpr uint8_t kiss_fesc = 0xDB;
constexpr uint8_t kiss_tfend = 0xDC;
constexpr uint8_t kiss_tfesc = 0xDD;
constexpr uint8_t kiss_cmd_data = 0x00;

constexpr size_t caps_payload_size = 29;

uint16_t read_le16(const uint8_t* p) {
    return static_cast<uint16_t>(static_cast<uint16_t>(p[0]) |
                                 (static_cast<uint16_t>(p[1]) << 8U));
}

uint32_t read_le32(const uint8_t* p) {
    return static_cast<uint32_t>(p[0]) |
           (static_cast<uint32_t>(p[1]) << 8U) |
           (static_cast<uint32_t>(p[2]) << 16U) |
           (static_cast<uint32_t>(p[3]) << 24U);
}

bool is_air_kind(uint8_t b) {
    return b == static_cast<uint8_t>(EnvelopeKind::SecureData) ||
           b == static_cast<uint8_t>(EnvelopeKind::SecureAck) ||
           b == static_cast<uint8_t>(EnvelopeKind::PairPacket) ||
           b == static_cast<uint8_t>(EnvelopeKind::Sos) ||
           b == static_cast<uint8_t>(EnvelopeKind::Group) ||
           b == static_cast<uint8_t>(EnvelopeKind::Hail);
}

} // namespace

Adapter::Adapter(uint8_t self_slot, Profile profile)
    : self_slot_(self_slot == 2 ? 2 : 1), profile_(profile) {}

void Adapter::set_profile(Profile profile) {
    profile_ = profile;
    reader_.reset();
    kiss_rx_.clear();
    kiss_ready_.clear();
    kiss_in_frame_ = false;
    kiss_escape_ = false;
    caps_.discovered = false;
    if (profile_ == Profile::KissTnc) {
        caps_.name = "KISS-MODEM";
    } else if (profile_ == Profile::RawTransparent) {
        caps_.name = "RAW-UART";
    } else {
        caps_.name = "GENERIC-POD";
    }
}

void Adapter::configure_manual(uint16_t mtu, uint32_t air_bps) {
    caps_.mtu = static_cast<uint16_t>(
        std::clamp<size_t>(mtu, min_mtu, max_mtu));
    caps_.air_bps = std::clamp<uint32_t>(air_bps, 300U, 250000U);
}

std::vector<uint8_t> Adapter::on_pod_hot_swap() {
    reader_.reset();
    kiss_rx_.clear();
    kiss_ready_.clear();
    kiss_in_frame_ = false;
    kiss_escape_ = false;
    caps_.discovered = false;
    if (profile_ == Profile::SrpV2) {
        caps_.mtu = static_cast<uint16_t>(default_mtu);
        caps_.name = "PROBING-POD";
        return build_get_caps_probe();
    }
    return {};
}

std::vector<uint8_t> Adapter::pod_command(std::vector<uint8_t> payload) const {
    if (profile_ != Profile::SrpV2) return {};
    stm32::Frame frame;
    frame.node = self_slot_;
    frame.type = static_cast<uint8_t>(stm32::Type::Data);
    frame.payload = std::move(payload);
    std::vector<uint8_t> out;
    stm32::encode(frame, out);
    return out;
}

std::vector<uint8_t> Adapter::build_get_caps_probe() const {
    return pod_command({static_cast<uint8_t>(EnvelopeKind::PodGetCaps)});
}

std::vector<uint8_t> Adapter::build_pod_config(uint32_t freq_hz, int8_t power_dbm, uint8_t sf) const {
    return pod_command({
        static_cast<uint8_t>(EnvelopeKind::PodConfig),
        static_cast<uint8_t>(freq_hz & 0xFFU),
        static_cast<uint8_t>((freq_hz >> 8U) & 0xFFU),
        static_cast<uint8_t>((freq_hz >> 16U) & 0xFFU),
        static_cast<uint8_t>((freq_hz >> 24U) & 0xFFU),
        static_cast<uint8_t>(power_dbm),
        sf
    });
}

std::vector<uint8_t> Adapter::build_pod_sound(uint16_t tone_hz, uint16_t ms) const {
    if (!(caps_.flags & caps_flag_sound)) return {};
    return pod_command({
        static_cast<uint8_t>(EnvelopeKind::PodSound),
        static_cast<uint8_t>(tone_hz & 0xFFU),
        static_cast<uint8_t>(tone_hz >> 8U),
        static_cast<uint8_t>(ms & 0xFFU),
        static_cast<uint8_t>(ms >> 8U)
    });
}

// An older pod would send an unknown command on air, so these commands wait for the mesh flag.
std::vector<uint8_t> Adapter::build_pod_relay(bool on) const {
    if (!caps_.mesh()) return {};
    return pod_command({static_cast<uint8_t>(EnvelopeKind::PodRelay), static_cast<uint8_t>(on ? 1 : 0)});
}

std::vector<uint8_t> Adapter::build_pod_taken(const OpaquePacket& packet) const {
    std::vector<uint8_t> wire;
    if (!caps_.mesh() || !encode_tx(packet, wire)) return {};
    return pod_command({static_cast<uint8_t>(EnvelopeKind::PodTaken), wire[wire.size() - 1], wire[wire.size() - 2]});
}

std::vector<uint8_t> Adapter::build_pod_rear(uint8_t percent, uint8_t queue, uint8_t unread) const {
    if (!caps_.rear) return {};
    return pod_command({static_cast<uint8_t>(EnvelopeKind::PodRear), percent, queue, unread});
}

std::vector<uint8_t> Adapter::build_pod_address(uint16_t address, uint8_t limit) const {
    if (!caps_.mesh()) return {};
    return pod_command({static_cast<uint8_t>(EnvelopeKind::PodAddress), static_cast<uint8_t>(address & 0xFFU), static_cast<uint8_t>(address >> 8U), limit});
}

size_t Adapter::effective_mtu() const {
    // Reserve 1 byte inside the wire payload for the EnvelopeKind discriminator.
    const size_t raw = std::clamp<size_t>(caps_.mtu, min_mtu, max_mtu);
    return raw > 1 ? raw - 1 : min_mtu;
}

uint32_t Adapter::recommended_ack_timeout_ms(unsigned hops) const {
    // Scale retry window dynamically with transmitter air bitrate so slow custom pods
    // (e.g. 300-1200 bps) never spuriously time out and fast pods feel snappy.
    const uint32_t bps = std::max<uint32_t>(caps_.air_bps, 300U);
    const uint32_t packet_ms = (static_cast<uint32_t>(effective_mtu() + 16U) * 10000U) / bps;
    // Every radio on the way sends the message and its receipt once more and waits before both.
    return std::clamp<uint32_t>(packet_ms * 4U + 1500U, 2000U, 15000U) + hops * packet_ms * 3U;
}

bool Adapter::encode_tx(const OpaquePacket& packet, std::vector<uint8_t>& wire_out) const {
    wire_out.clear();
    if (!is_air_kind(static_cast<uint8_t>(packet.kind))) return false;
    if (packet.bytes.empty() || packet.bytes.size() > effective_mtu()) return false;

    if (profile_ == Profile::KissTnc) {
        // KISS frame: FEND, CMD_DATA, [EnvelopeKind, sender_slot, payload..., CRC16 BE], FEND
        std::vector<uint8_t> body;
        body.reserve(packet.bytes.size() + 4);
        body.push_back(static_cast<uint8_t>(packet.kind));
        body.push_back(packet.sender_slot == 2 ? 2 : 1);
        body.insert(body.end(), packet.bytes.begin(), packet.bytes.end());
        const uint16_t crc = stm32::crc16_ccitt(body.data(), body.size());
        body.push_back(static_cast<uint8_t>(crc >> 8U));
        body.push_back(static_cast<uint8_t>(crc & 0xFFU));

        wire_out.reserve(body.size() + 8);
        wire_out.push_back(kiss_fend);
        wire_out.push_back(kiss_cmd_data);
        for (uint8_t b : body) {
            if (b == kiss_fend) {
                wire_out.push_back(kiss_fesc);
                wire_out.push_back(kiss_tfend);
            } else if (b == kiss_fesc) {
                wire_out.push_back(kiss_fesc);
                wire_out.push_back(kiss_tfesc);
            } else {
                wire_out.push_back(b);
            }
        }
        wire_out.push_back(kiss_fend);
        return true;
    }

    stm32::Frame frame;
    frame.node = packet.sender_slot == 2 ? 2 : 1;
    frame.type = static_cast<uint8_t>(stm32::Type::Data);
    frame.payload.reserve(1 + packet.bytes.size());
    frame.payload.push_back(static_cast<uint8_t>(packet.kind));
    frame.payload.insert(frame.payload.end(), packet.bytes.begin(), packet.bytes.end());
    return stm32::encode(frame, wire_out);
}

void Adapter::feed_rx(const uint8_t* data, size_t size) {
    if (!data || size == 0) return;
    if (profile_ != Profile::KissTnc) {
        reader_.push(data, size);
        return;
    }
    for (size_t i = 0; i < size; ++i) {
        const uint8_t b = data[i];
        if (b == kiss_fend) {
            if (kiss_in_frame_ && !kiss_rx_.empty()) {
                if (kiss_ready_.size() < 16) kiss_ready_.push_back(kiss_rx_);
                else ++kiss_errors_;
            }
            kiss_rx_.clear();
            kiss_in_frame_ = true;
            kiss_escape_ = false;
            continue;
        }
        if (!kiss_in_frame_) continue;
        if (kiss_rx_.size() >= max_mtu + 8) {
            ++kiss_errors_;
            kiss_rx_.clear();
            kiss_in_frame_ = false;
            continue;
        }
        if (kiss_escape_) {
            kiss_escape_ = false;
            if (b == kiss_tfend) {
                kiss_rx_.push_back(kiss_fend);
            } else if (b == kiss_tfesc) {
                kiss_rx_.push_back(kiss_fesc);
            } else {
                ++kiss_errors_;
                kiss_rx_.clear();
                kiss_in_frame_ = false;
            }
        } else if (b == kiss_fesc) {
            kiss_escape_ = true;
        } else {
            kiss_rx_.push_back(b);
        }
    }
}

bool Adapter::parse_caps_resp(const uint8_t* payload, size_t size) {
    if (size != caps_payload_size || payload[0] != static_cast<uint8_t>(EnvelopeKind::PodCapsResp)) {
        return false;
    }
    const uint16_t raw_mtu = read_le16(payload + 1);
    if (raw_mtu < min_mtu || raw_mtu > max_mtu) return false;
    caps_.discovered = true;
    caps_.mtu = raw_mtu;
    caps_.air_bps = std::clamp<uint32_t>(read_le32(payload + 3), 300U, 250000U);
    caps_.freq_hz = read_le32(payload + 7);
    caps_.power_dbm = static_cast<int8_t>(payload[11]);
    caps_.last_rssi = static_cast<int8_t>(payload[12]);
    caps_.last_snr = static_cast<int8_t>(payload[13]);
    caps_.flags = payload[14];
    char name_buf[15];
    std::memcpy(name_buf, payload + 15, 14);
    name_buf[14] = '\0';
    const bool mesh = (caps_.flags & caps_flag_mesh) != 0;
    if (mesh) name_buf[10] = '\0';
    caps_.relay = mesh && (payload[26] & 0x80U) != 0;
    caps_.hops = mesh ? payload[26] & 0x0FU : 0;
    caps_.load = mesh ? (payload[26] >> 4U) & 7U : 0;
    caps_.relayed = mesh ? read_le16(payload + 27) : 0;
    caps_.groups = mesh && (payload[25] & 1U) != 0;
    caps_.rear = mesh && (payload[25] & 2U) != 0;
    caps_.hails = mesh && (payload[25] & 4U) != 0;
    caps_.name = name_buf;
    if (caps_.name.empty()) caps_.name = "SRP2-POD";
    return true;
}

bool Adapter::poll_kiss(RxResult& out) {
    while (!kiss_ready_.empty()) {
        std::vector<uint8_t> raw = std::move(kiss_ready_.front());
        kiss_ready_.erase(kiss_ready_.begin());
        if (raw.size() < 6 || raw[0] != kiss_cmd_data) {
            ++kiss_errors_;
            continue;
        }
        const uint8_t* body = raw.data() + 1;
        const size_t body_len = raw.size() - 3;
        const uint16_t expected_crc = stm32::crc16_ccitt(body, body_len);
        const uint16_t got_crc = static_cast<uint16_t>(
            (static_cast<uint16_t>(raw[raw.size() - 2]) << 8U) | raw[raw.size() - 1]);
        if (expected_crc != got_crc || !is_air_kind(body[0])) {
            ++kiss_errors_;
            continue;
        }
        out.event = RxResult::Event::PacketReady;
        out.packet.kind = static_cast<EnvelopeKind>(body[0]);
        out.packet.sender_slot = body[1];
        out.packet.bytes.assign(body + 2, body + body_len);
        return true;
    }
    return false;
}

bool Adapter::poll_framed(RxResult& out) {
    stm32::Frame frame;
    while (reader_.next(frame)) {
        if (frame.type != static_cast<uint8_t>(stm32::Type::Data) || frame.payload.empty()) {
            continue;
        }
        const uint8_t tag = frame.payload[0];
        if (profile_ == Profile::SrpV2 && tag == static_cast<uint8_t>(EnvelopeKind::PodCapsResp)) {
            if (parse_caps_resp(frame.payload.data(), frame.payload.size())) {
                out.event = RxResult::Event::PodCapsUpdated;
                out.caps = caps_;
                return true;
            }
            continue;
        }
        if (is_air_kind(tag) && frame.payload.size() > 1) {
            out.event = RxResult::Event::PacketReady;
            out.packet.kind = static_cast<EnvelopeKind>(tag);
            out.packet.sender_slot = frame.node;
            out.packet.bytes.assign(frame.payload.begin() + 1, frame.payload.end());
            return true;
        }
    }
    return false;
}

bool Adapter::poll_rx(RxResult& out) {
    out = RxResult{};
    return profile_ == Profile::KissTnc ? poll_kiss(out) : poll_framed(out);
}

} // namespace radio_hal
