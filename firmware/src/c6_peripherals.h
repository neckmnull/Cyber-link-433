#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace peripherals {

// Gray-code quadrature decoder for EC11 rotary encoder (immune to contact bounce).
class QuadratureDecoder {
public:
    // Feeds active-low or logic levels of A (CLK) and B (DT).
    // Returns -1 (CCW detent), +1 (CW detent), or 0.
    int8_t update(bool a, bool b);
    void reset();

private:
    uint8_t prev_ab_ = 0xFF;
    int8_t accum_ = 0;
};

enum class ButtonEvent : uint8_t { None = 0, ShortPress = 1, LongPress = 2 };

class ButtonTracker {
public:
    explicit ButtonTracker(uint32_t long_press_ms = 1200, uint32_t debounce_ms = 35);
    ButtonEvent update(bool pressed, uint32_t now_ms);

private:
    uint32_t long_press_ms_;
    uint32_t debounce_ms_;
    bool stable_pressed_ = false;
    bool last_raw_ = false;
    bool long_fired_ = false;
    uint32_t last_change_ms_ = 0;
    uint32_t pressed_at_ms_ = 0;
};

enum class AlertKind : uint8_t {
    PodReady = 0,
    PairStart = 1,
    SasConfirmed = 2,
    MsgReceived = 3,
    AckDelivered = 4,
    TamperAlarm = 5
};

struct AlertOutput {
    uint16_t tone_hz = 0; // 0 = buzzer silent
    bool vibro_on = false;
    uint16_t step_ms = 0; // how long this tone lasts in all
};

// Non-blocking polyphonic buzzer + haptic vibro sequencer with Stealth Silent support.
class AlertSequencer {
public:
    void set_stealth_silent(bool silent) { stealth_silent_ = silent; }
    bool stealth_silent() const { return stealth_silent_; }

    void trigger(AlertKind kind);
    AlertOutput tick(uint32_t now_ms);
    bool active() const { return !steps_.empty(); }

private:
    struct Step {
        uint16_t tone_hz;
        bool vibro;
        uint16_t duration_ms;
    };
    bool stealth_silent_ = false;
    std::vector<Step> steps_;
    size_t index_ = 0;
    bool started_ = false;
    uint32_t step_start_ms_ = 0;
};

struct BatteryReading {
    bool present = false;
    bool charging = false;
    bool low_battery = false;
    int vbat_mv = 0;
    uint8_t percent = 0;
    std::string badge; // <= 14 ASCII chars: "86% 4.02V", "CHG 92% 4.11V", "LOW 8% 3.37V", "USB"
};

// Evaluates 1S2P 18650 state-of-charge from IO3 (100k/100k divider) and IO11 (TP4056 active-low CHRG).
class BatteryMonitor {
public:
    static uint8_t percent_from_mv(int vbat_mv);
    BatteryReading update(int adc_pin_mv, bool chrg_active_low);
    const BatteryReading& last() const { return last_; }
    static std::string format_header_line(uint8_t node_id, const BatteryReading& reading);

private:
    bool initialized_ = false;
    int ema_mv_ = 0;
    bool low_battery_ = false;
    BatteryReading last_{};
};

enum class UiVaultState : uint8_t {
    Uninitialized = 0,
    Locked = 1,
    Armed = 2,
    DecoyMode = 3,
    Zeroized = 4
};

struct UiContext {
    UiVaultState vault_state = UiVaultState::Uninitialized;
    bool waiting_sas = false;
    std::string sas_code;
    bool e2ee_active = false;
    bool wifi_ap_on = false;
    bool stealth_silent = false;
    bool range_far = false;
    bool sos = false;
    uint32_t now_ms = 0;
};

struct UiAction {
    enum class Kind : uint8_t {
        None = 0,
        ProvisionPins,
        UnlockPin,
        ConfirmSas,
        CancelPair,
        PairProximity,
        PairRadio,
        SendText,
        ToggleWifi,
        HotSwapPod,
        ToggleSilent,
        Lock,
        ShowQr,
        ToggleRange,
        ToggleSos
    };
    Kind kind = Kind::None;
    std::string arg1;
    std::string arg2;
};

// Standalone EC11 + PAIR handheld controller for 1.47" ST7789 LCD (<= 28 UTF-8 chars per line):
// supports boot PIN provisioning, masked unlock, SAS verification, tactical quick messages,
// rotary Cyrillic/ASCII text composer, pairing, Wi-Fi Web Chat toggle, and Radio Pod hot-swap.
class HandheldUi {
public:
    UiAction step(const UiContext& ctx, int8_t enc_delta,
                  ButtonEvent enc_sw, ButtonEvent pair_btn);
    std::string footer_line(const UiContext& ctx) const;
    bool confirming_sos() const { return confirm_sos_; }
    bool is_composing() const { return composing_; }
    void reset_pin_entry();

private:
    bool confirm_sos_ = false;
    uint32_t sos_prompt_ms_ = 0;
    UiVaultState prev_vault_state_ = UiVaultState::Uninitialized;
    bool prev_e2ee_active_ = false;
    int pin_stage_ = 0; // 0 = PIN1 / Unlock PIN, 1 = Duress PIN2
    int pin_wheel_idx_ = 0;
    std::string pin1_;
    std::string pin2_;
    std::string pin_error_;
    int menu_idx_ = 7; // Default to "[Спарить 2.4 ГГц]" right after unlock before E2EE is active
    bool composing_ = false;
    int compose_idx_ = 1; // Starts on 'А'
    std::string compose_buf_;
};

#ifdef ESP_PLATFORM
// Hardware bindings for Waveshare ESP32-C6-LCD-1.47 RED CORE:
//   IO2  = passive buzzer on LEDC_TIMER_1 / CH_1 (ST7789 backlight owns LEDC_TIMER_0!)
//   IO23 = 3V vibromotor via NPN switch
//   IO17 / IO20 / IO10 = EC11 encoder (A / B / SW)
//   IO9  = onboard BOOT button (PAIR / Stealth Silent)
//   IO11 = optional TP4056 active-low CHRG status (Pogo-Pin #4, internal pull-up)
bool hw_init();
void hw_apply_alert(const AlertOutput& out);
void hw_poll_inputs(uint32_t now_ms, int8_t& enc_delta_out,
                    ButtonEvent& enc_sw_out, ButtonEvent& pair_btn_out);
bool hw_is_charging();
#endif

} // namespace peripherals
