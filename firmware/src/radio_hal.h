#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "stm32_protocol.h"

// RED CORE <-> BLACK RADIO POD universal modular radio HAL.
// Open SOS, encrypted envelopes (SecureData / SecureAck / PairPacket) or local
// pod control envelopes (GetCaps / CapsResp / Config) cross this boundary.
namespace radio_hal {

enum class Profile : uint8_t {
    SrpV2 = 0,         // Smart Radio Pod (0xA5 + CRC16 + 0xE4/0xE5/0xE6 capability passport)
    KissTnc = 1,       // Standard KISS TNC 0xC0 (FEND/FESC) for VHF/HF/FSK/custom modems
    RawTransparent = 2 // Raw 0xA5 framed stream for bare UART transceivers (E32/HC-12/custom)
};

enum class EnvelopeKind : uint8_t {
    SecureData = 0xE1,
    SecureAck = 0xE2,
    PairPacket = 0xE3,
    PodGetCaps = 0xE4,
    PodCapsResp = 0xE5,
    PodConfig = 0xE6,
    Sos = 0xE7,
    PodSound = 0xE8,
    PodRelay = 0xE9,
    PodTaken = 0xEA,
    PodAddress = 0xEB,
    Group = 0xED, // for several radios at once, see group.h
    PodRear = 0xEE,
    Hail = 0xEF // to the radio with this number, see people.h
};

constexpr size_t min_mtu = 32;
constexpr size_t max_mtu = 240;
constexpr size_t default_mtu = 220;

constexpr uint8_t caps_flag_ordered_tx = 0x10;
constexpr uint8_t caps_flag_sos_tx = 0x20;
constexpr uint8_t caps_flag_sound = 0x40;   // the pod has a buzzer
constexpr uint8_t caps_flag_mesh = 0x80;    // the pod sends on the packets of others, see pod_mesh.h
constexpr uint8_t caps_flag_sf_ctrl = 0x08; // the pod can switch between SF7 and SF9
constexpr uint8_t caps_flag_power_ctrl = 0x04;

struct PodCaps {
    bool discovered = false;
    uint16_t mtu = static_cast<uint16_t>(default_mtu);
    uint32_t air_bps = 5470;
    uint32_t freq_hz = 433175000U;
    int8_t power_dbm = -5;
    int8_t last_rssi = 0;
    int8_t last_snr = 0;
    uint8_t flags = 0;
    std::string name = "GENERIC-POD";
    bool relay = false;   // sends on the packets of others
    uint8_t hops = 0;     // how many radios sent on the last packet
    uint8_t load = 0;     // how crowded the air is, 0..7
    uint16_t relayed = 0; // how many packets of others it has sent on
    bool groups = false;  // knows that packets of a group are for everybody
    bool rear = false;    // has the screen on the back
    bool hails = false;   // finds a radio by its number
    bool mesh() const { return discovered && (flags & caps_flag_mesh) != 0; }
};

// Opaque payload crossing the RED <-> BLACK boundary; only Sos carries plaintext.
struct OpaquePacket {
    EnvelopeKind kind = EnvelopeKind::SecureData;
    uint8_t sender_slot = 1; // 1 or 2 for STM32 v1 wire compatibility
    std::vector<uint8_t> bytes;
};

struct RxResult {
    enum class Event { None, PacketReady, PodCapsUpdated };
    Event event = Event::None;
    OpaquePacket packet;
    PodCaps caps;
};

class Adapter {
public:
    explicit Adapter(uint8_t self_slot = 1, Profile profile = Profile::SrpV2);

    void set_profile(Profile profile);
    Profile profile() const { return profile_; }

    // Manual MTU/rate override for KissTnc / RawTransparent custom transmitter modules.
    void configure_manual(uint16_t mtu, uint32_t air_bps);

    // Flushes partial RX state after MTS-202 DPDT hot-swap without affecting RED CORE keys.
    // Returns bytes to transmit immediately (e.g. GET_CAPS probe in SrpV2 mode).
    std::vector<uint8_t> on_pod_hot_swap();

    // Builds an SRP v2 GET_CAPS or CONFIG control frame (empty if not in SrpV2 profile).
    std::vector<uint8_t> build_get_caps_probe() const;
    std::vector<uint8_t> build_pod_config(uint32_t freq_hz, int8_t power_dbm, uint8_t sf) const;
    std::vector<uint8_t> build_pod_sound(uint16_t tone_hz, uint16_t ms) const;
    std::vector<uint8_t> build_pod_relay(bool on) const;
    // Tells the pod that `packet` was for us, so it does not send it on.
    std::vector<uint8_t> build_pod_taken(const OpaquePacket& packet) const;
    // By this number other pods find the way to us; our packets may pass up to `limit` of them.
    std::vector<uint8_t> build_pod_address(uint16_t address, uint8_t limit) const;

    // For the screen on the back, 255 = unknown.
    std::vector<uint8_t> build_pod_rear(uint8_t percent, uint8_t queue, uint8_t unread) const;

    // Encodes an opaque ciphertext/pairing packet into wire bytes for UART1 Radio Bay.
    bool encode_tx(const OpaquePacket& packet, std::vector<uint8_t>& wire_out) const;

    // Feeds raw bytes received from UART1 Radio Bay and extracts decoded packets / pod caps.
    void feed_rx(const uint8_t* data, size_t size);
    bool poll_rx(RxResult& out);

    const PodCaps& caps() const { return caps_; }
    size_t effective_mtu() const;
    // `hops`: how many radios may stand between the two.
    uint32_t recommended_ack_timeout_ms(unsigned hops = 0) const;
    uint32_t rx_errors() const { return reader_.errors() + kiss_errors_; }

private:
    bool poll_kiss(RxResult& out);
    bool poll_framed(RxResult& out);
    bool parse_caps_resp(const uint8_t* payload, size_t size);
    std::vector<uint8_t> pod_command(std::vector<uint8_t> payload) const;

    uint8_t self_slot_;
    Profile profile_;
    PodCaps caps_;
    stm32::FrameReader reader_;
    std::vector<uint8_t> kiss_rx_;
    std::vector<std::vector<uint8_t>> kiss_ready_;
    bool kiss_in_frame_ = false;
    bool kiss_escape_ = false;
    uint32_t kiss_errors_ = 0;
};

} // namespace radio_hal
