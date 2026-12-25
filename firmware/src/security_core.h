#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace security {

using Key32 = std::array<uint8_t, 32>;
using Nonce13 = std::array<uint8_t, 13>;

constexpr uint8_t secure_wire_version = 2;
constexpr uint8_t open_wire_version = 3; // the same, readable by everybody: the callsign mode
constexpr size_t max_callsign = 10;
constexpr int max_pin_attempts = 5;
constexpr int proximity_min_rssi_dbm = -45;
constexpr size_t max_skipped_keys = 8;
// Lost frames a receiver may catch up over; beyond it a new pairing is needed.
constexpr uint32_t max_rx_gap = 1024;

// Constant-time memory zeroization and byte comparison.
void secure_zero(void* ptr, size_t len);
bool constant_time_eq(const uint8_t* a, const uint8_t* b, size_t len);

// Random bytes from a generator seeded by the hardware on the first call. That call must come
// before the ADC and Wi-Fi start: the hardware noise source cannot be shared with them.
void fill_random(uint8_t* out, size_t len);

// Verified cryptographic primitives (hardware mbedTLS on ESP-IDF, constant-time RFC on host).
void sha256(const uint8_t* data, size_t len, uint8_t out[32]);
void hmac_sha256(const uint8_t* key, size_t key_len, const uint8_t* data, size_t data_len, uint8_t out[32]);
void hkdf_sha256(const uint8_t* salt, size_t salt_len, const uint8_t* ikm, size_t ikm_len,
                 const uint8_t* info, size_t info_len, uint8_t* okm, size_t okm_len);
void pbkdf2_hmac_sha256(const uint8_t* pass, size_t pass_len, const uint8_t* salt, size_t salt_len,
                        uint32_t iterations, uint8_t* out, size_t out_len);

// AES-256-CCM (RFC 3610) with 13-byte nonce (L=2) and 8-byte or 16-byte authentication tag.
bool aes256_ccm_encrypt(const Key32& key, const Nonce13& nonce,
                        const uint8_t* aad, size_t aad_len,
                        const uint8_t* plain, size_t plain_len,
                        uint8_t* cipher, uint8_t* tag, size_t tag_len);
bool aes256_ccm_decrypt(const Key32& key, const Nonce13& nonce,
                        const uint8_t* aad, size_t aad_len,
                        const uint8_t* cipher, size_t cipher_len,
                        const uint8_t* tag, size_t tag_len, uint8_t* plain);

// RFC 7748 X25519 constant-time elliptic-curve Diffie-Hellman.
void x25519_public_from_private(const Key32& priv, Key32& pub_out);
bool x25519_shared_secret(const Key32& priv, const Key32& peer_pub, Key32& shared_out);

// ============================================================================
// SecurityVault: PIN / Duress PIN / KEK in SRAM / DEK / <2ms Crypto-Shredding
// ============================================================================
enum class VaultState : uint8_t {
    Uninitialized = 0,
    Locked = 1,
    Armed = 2,
    DecoyMode = 3,
    Zeroized = 4
};

struct VaultBlob {
    bool provisioned = false;
    uint32_t pbkdf2_iters = 20000;
    uint8_t failed_attempts = 0;
    std::array<uint8_t, 16> salt{};
    Nonce13 wrap_nonce{};
    std::array<uint8_t, 32> wrapped_kek{};
    std::array<uint8_t, 16> wrap_tag{};
    std::array<uint8_t, 32> duress_hash{};
};

class SecurityVault {
public:
    SecurityVault();
    ~SecurityVault();

    // Initializes the vault with distinct normal PIN and Duress PIN using 64 bytes of TRNG entropy.
    bool provision(const std::string& normal_pin, const std::string& duress_pin,
                   const uint8_t entropy64[64], uint32_t pbkdf2_iters = 20000);

    bool load_blob(const VaultBlob& blob);
    const VaultBlob& blob() const { return blob_; }

    // Unlocks into Armed (normal PIN), silently Crypto-Shreds into DecoyMode (duress PIN),
    // or Zeroizes after 5 consecutive wrong PINs. The PIN is checked in every state, so an
    // open vault does not accept any code: read last_pin_ok(), the state alone may stay Armed.
    // `persist` stores blob() and is called before the check, so that cutting the power during
    // the check does not give a free attempt.
    VaultState unlock(const std::string& pin, const uint8_t wipe_noise32[32], void (*persist)() = nullptr);
    bool last_pin_ok() const { return last_pin_ok_; }

    // Drops KEK/DEK from SRAM until the next PIN. A decoy locks and reopens the same way.
    void lock();

    // Immediate <2ms Crypto-Shredding triggered by 0.01mm tamper, CD4013 != [1,0], or PANIC.
    void zeroize(const uint8_t wipe_noise32[32]);

    VaultState state() const { return state_; }
    uint8_t failed_attempts() const {
        return decoy_ ? static_cast<uint8_t>(decoy_failed_) : blob_.failed_attempts;
    }

    // Encrypts/decrypts NVS/microSD storage chunks under DEK (only available in Armed state).
    bool encrypt_storage_chunk(uint32_t chunk_id, const std::vector<uint8_t>& plain,
                               std::vector<uint8_t>& out) const;
    bool decrypt_storage_chunk(uint32_t chunk_id, const std::vector<uint8_t>& in,
                               std::vector<uint8_t>& plain) const;

    // Derives deterministic device identity X25519 secret from KEK (Armed only).
    bool derive_identity_x25519(Key32& priv_out, Key32& pub_out) const;

    // The key of the talk on the microSD card, from DEK (Armed only).
    bool derive_history_key(Key32& out) const;

private:
    VaultState state_ = VaultState::Uninitialized;
    VaultBlob blob_{};
    Key32 kek_{};
    Key32 dek_{};
    bool last_pin_ok_ = false;
    // The blob is shredded in a decoy; these keep it answering like a real vault until reboot.
    bool decoy_ = false;
    int decoy_failed_ = 0;
    std::array<uint8_t, 16> decoy_salt_{};
    std::array<uint8_t, 32> decoy_hash_{};
    uint32_t decoy_iters_ = 1;
};

// ============================================================================
// RatchetChannel: AES-256-CCM (8B tag) + HKDF Chain Ratchet + 64-bit Anti-Replay
//                 + Rolling 2-byte Ephemeral Node Tag
// ============================================================================
struct SessionKeys {
    Key32 tx_chain{};
    Key32 rx_chain{};
    Key32 tag_key{};
    std::array<uint8_t, 5> epoch{};
};

class RatchetChannel {
public:
    RatchetChannel() = default;
    ~RatchetChannel();

    // What the flash remembers about the keys on the card: an old copy of the card must not bring used numbers back,
    // neither our own nor those of texts that have been read.
    struct Mark {
        std::array<uint8_t, 5> epoch{};
        uint32_t tx = 0; // numbers from here on have not been used
        uint32_t rx = 0; // nothing below is read again
    };
    // Called with new keys, before the first packet of every 16 and for every packet that was read. If it fails,
    // nothing is sent or read.
    void on_mark(bool (*store)(const Mark&)) { store_ = store; }

    void activate(const SessionKeys& keys);
    void clear();
    bool active() const { return active_; }

    // The keys for the packets to come; nothing in it opens the packets of the past.
    static constexpr size_t state_size = 32 * 3 + 5 + 4 * 3 + 1 + 8;
    using State = std::array<uint8_t, state_size>;
    void save(State& out) const;
    bool load(const State& in, const Mark& mark);

    // From now on own packets are signed but not encrypted and carry this name; "" encrypts again.
    void set_callsign(const std::string& callsign) { callsign_ = callsign; }
    // The last packet that was read came open.
    bool last_open() const { return last_open_; }

    // Rolling 2-byte sender tag hides static node_id from passive SDR observers.
    uint16_t rolling_tag_for(uint32_t counter) const;

    // Encrypts a UTF-8 chat message (with 16-bit msg_id) into an opaque AEAD payload.
    bool encrypt_message(uint16_t msg_id, const std::string& text, std::vector<uint8_t>& out_payload);
    // Decrypts and authenticates an AEAD message; rejects replays, tampering, and plaintext.
    bool decrypt_message(const std::vector<uint8_t>& in_payload, uint16_t& msg_id_out, std::string& text_out);

    bool encrypt_ack(uint16_t msg_id, std::vector<uint8_t>& out_payload);
    bool decrypt_ack(const std::vector<uint8_t>& in_payload, uint16_t& msg_id_out);

    uint32_t tx_counter() const { return tx_counter_; } // number of the next packet
    uint32_t rx_counter() const { return rx_chain_counter_; }
    // Number of a received packet; trust it only after the packet has been decrypted.
    static uint32_t counter_of(const std::vector<uint8_t>& payload);

private:
    struct SkippedKey {
        bool used = false;
        uint32_t counter = 0;
        Key32 key{};
    };

    static constexpr uint32_t mark_step = 16;
    static constexpr uint32_t max_behind = 4096; // so many packets the card may miss
    bool seal(uint8_t dir, uint16_t msg_id, const std::string& text, std::vector<uint8_t>& out_payload);
    bool open(uint8_t dir, const std::vector<uint8_t>& in_payload, uint16_t& msg_id_out, std::string& text_out);
    static void step_chain(Key32& chain_key, Key32& msg_key_out);
    bool obtain_rx_key(uint32_t counter, Key32& msg_key_out);
    bool check_and_mark_replay(uint32_t counter);
    Nonce13 make_nonce(uint8_t dir_flag, uint32_t counter) const;

    bool active_ = false;
    SessionKeys keys_{};
    bool (*store_)(const Mark&) = nullptr;
    std::string callsign_;
    bool last_open_ = false;
    uint32_t tx_counter_ = 0;
    uint32_t tx_marked_ = 0;
    uint32_t rx_chain_counter_ = 0;
    bool has_rx_highest_ = false;
    uint32_t rx_highest_ = 0;
    uint64_t rx_window_mask_ = 0;
    std::array<SkippedKey, max_skipped_keys> skipped_{};
};

// Recognizes a retransmission of a message that was already authenticated: its ACK was lost,
// so it is acknowledged again. The ratchet itself rejects the repeated counter as a replay.
class AckCache {
public:
    void remember(const std::vector<uint8_t>& payload, uint16_t msg_id);
    // True at most max_repeats times per message, so replays cannot keep the radio transmitting.
    bool repeated(const std::vector<uint8_t>& payload, uint16_t& msg_id_out);
    void clear();

private:
    static constexpr int max_repeats = 3;
    struct Entry {
        std::array<uint8_t, 32> digest{};
        uint16_t msg_id = 0;
        int left = 0;
    };
    std::array<Entry, 4> entries_{};
    size_t next_ = 0;
};

// "1a2b-3c4d-5e6f-7a8b": hash of a radio's long-term public key.
std::string key_fingerprint(const Key32& static_pub);

// Which side of its pair a radio is, 1 or 2. Both find the same from their long-term keys, so all radios
// have the same firmware.
uint8_t side_of(const Key32& own_pub, const Key32& peer_pub);

// ============================================================================
// ResumeSession: new session keys after a reboot, without comparing a code again
//   Both sides know each other's long-term key from the first pairing. They exchange fresh
//   ephemeral keys and mix all four X25519 results (as in Noise KK), so counters always start
//   with new keys and nothing about a session is ever stored.
// ============================================================================
constexpr uint8_t resume_wire = 0x03; // first byte; pairing uses 0x01 and 0x02
constexpr size_t resume_packet_size = 3 + 32 + 16;

class ResumeSession {
public:
    ResumeSession() = default;
    ~ResumeSession();

    // Remembers who to talk to. Nothing is sent until begin() or a packet from the peer.
    void configure(const Key32& self_static_priv, const Key32& peer_static_pub);
    void clear();
    bool configured() const { return configured_; }

    // Starts an exchange with a fresh ephemeral key; the caller sends packet() on a timer.
    void begin(const uint8_t entropy32[32]);
    bool running() const { return running_; }
    void stop();
    std::vector<uint8_t> packet() const;

    // Returns the answer to send, if any. Established keys appear in take_keys() once.
    std::vector<uint8_t> on_packet(const std::vector<uint8_t>& pkt, const uint8_t entropy32[32]);
    bool take_keys(SessionKeys& out);

private:
    void derive();
    void tag(uint8_t id, uint8_t flags, const Key32& ephem_pub, uint8_t out16[16]) const;

    bool configured_ = false;
    bool running_ = false;
    bool have_peer_ = false; // peer_ephem_pub_ belongs to the current exchange
    bool done_ = false;      // the peer proved that it has the same keys
    bool keys_ready_ = false;
    uint8_t self_id_ = 1;
    uint8_t peer_id_ = 2;
    Key32 static_priv_{};
    Key32 peer_static_pub_{};
    Key32 hello_key_{};   // from the long-term keys only: tells our peer from strangers
    Key32 ephem_priv_{};
    Key32 ephem_pub_{};
    Key32 peer_ephem_pub_{};
    Key32 confirm_key_{}; // from the whole exchange: proves that the peer is live
    SessionKeys keys_{};
};

// ============================================================================
// PairingSession: Contactless Zero-TOFU RF Pairing
//   Commit-then-Reveal + 6-digit SAS + HS_FRAG / 32-bit SACK fragmentation
// ============================================================================
enum class PairingMedium : uint8_t {
    ProximityEspNow = 0, // Enforces RSSI >= -45 dBm (10-40 cm tap zone)
    RadioPod = 1         // Over swappable BLACK RADIO POD (supports HS_FRAG/SACK for any MTU)
};

enum class PairState : uint8_t {
    Idle = 0,
    WaitCommit = 1,
    WaitReveal = 2,
    WaitSasConfirm = 3,
    WaitPeerConfirm = 4,
    Established = 5,
    MitmDetected = 6
};

class PairingSession {
public:
    PairingSession() = default;
    ~PairingSession();

    // Starts a fresh contactless pairing run using 48 bytes of TRNG entropy.
    // Returns initial PairPacket frames (fragmented to max_payload_bytes) to send.
    std::vector<std::vector<uint8_t>> start(PairingMedium medium, const Key32& self_static_priv,
                                            const uint8_t entropy48[48], size_t max_payload_bytes = 220);

    // Feeds an incoming PairPacket (with RSSI for proximity gate).
    // Returns any outgoing response/SACK/reveal/confirm packets to send.
    std::vector<std::vector<uint8_t>> on_packet(const std::vector<uint8_t>& pkt, int8_t rssi_dbm);

    // Call on a timer: asks for missing HS_FRAG pieces, otherwise repeats what the peer may have
    // missed. The first commit is always lost when the second radio starts pairing later.
    std::vector<std::vector<uint8_t>> build_sack_or_retry();

    // User physically confirms the 6-digit SAS on EC11 -> returns PairConfirm packet.
    std::vector<std::vector<uint8_t>> confirm_sas();

    void reset();

    PairState state() const { return state_; }
    uint32_t sas_code() const { return sas_code_; }
    std::string sas_string() const;
    bool export_session_keys(SessionKeys& out) const;
    // "1a2b-3c4d-5e6f-7a8b": hash of the peer's long-term key, empty before the reveal.
    std::string peer_fingerprint() const;
    bool peer_static(Key32& out) const;
    PairingMedium medium() const { return medium_; }

private:
    std::vector<std::vector<uint8_t>> fragment_message(uint8_t msg_id, const std::vector<uint8_t>& body) const;
    bool ingest_fragment(const std::vector<uint8_t>& pkt, uint8_t& out_msg_id,
                         std::vector<uint8_t>& full_body, std::vector<std::vector<uint8_t>>& replies);
    std::vector<std::vector<uint8_t>> handle_logical_message(const std::vector<uint8_t>& body);
    std::vector<std::vector<uint8_t>> build_confirm(uint8_t kind);
    void compute_transcript_and_sas();

    PairState state_ = PairState::Idle;
    PairingMedium medium_ = PairingMedium::ProximityEspNow;
    uint8_t self_id_ = 1;
    uint8_t peer_id_ = 2;
    size_t max_payload_ = 220;

    Key32 self_static_priv_{};
    Key32 self_static_pub_{};
    Key32 self_ephem_priv_{};
    Key32 self_ephem_pub_{};
    std::array<uint8_t, 16> self_nonce_{};
    std::array<uint8_t, 32> self_commit_{};
    std::vector<uint8_t> self_commit_body_;
    std::vector<uint8_t> self_reveal_body_;

    bool has_peer_commit_ = false;
    bool has_peer_reveal_ = false;
    bool sas_confirmed_local_ = false;
    bool sas_confirmed_peer_ = false;
    std::array<uint8_t, 32> peer_commit_{};
    std::array<uint8_t, 16> peer_nonce_{};
    Key32 peer_ephem_pub_{};
    Key32 peer_static_pub_{};
    std::vector<uint8_t> peer_reveal_body_;

    std::array<uint8_t, 32> transcript_{};
    Key32 confirm_key_{};
    uint32_t sas_code_ = 0;
    SessionKeys derived_keys_{};

    // HS_FRAG reassembly and TX cache for SACK selective retransmission.
    uint8_t last_tx_msg_id_ = 0;
    std::vector<std::vector<uint8_t>> last_tx_frags_;
    uint8_t rx_frag_msg_id_ = 0;
    uint8_t rx_frag_total_ = 0;
    uint32_t rx_frag_mask_ = 0;
    std::vector<std::vector<uint8_t>> rx_frags_;
};

} // namespace security
