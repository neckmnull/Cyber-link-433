#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "menu.h"
#include "people.h"
#include "security_core.h"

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

// A radio without the knob has only BOOT: the length of a press chooses what happens when it is released.
class OneButton {
public:
    enum class Step : uint8_t { None, Next, Ok, Back, Hold };
    Step update(bool pressed, uint32_t now_ms); // on release
    Step held() const { return held_; }         // what a release would do now
    static constexpr uint32_t ok_ms = 400, back_ms = 1200, hold_ms = 2500;

private:
    bool down_ = false;
    uint32_t since_ = 0;
    Step held_ = Step::None;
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

private:
    bool initialized_ = false;
    int ema_mv_ = 0;
    bool low_battery_ = false;
    BatteryReading last_{};
};

using UiVaultState = security::VaultState;

struct UiContext {
    UiVaultState vault_state = UiVaultState::Uninitialized;
    bool waiting_sas = false;
    bool e2ee_active = false;
    bool sos = false;
    std::string group;  // its name, "" without one
    std::string invite; // the group that calls us
    bool call = false;  // somebody wants to be our friend
    chat::Search::State find = chat::Search::State::Idle;
    std::string find_number;
    std::string nick;   // our own
    bool mitm = false; // the alarm is on the screen
    int read_total = 0; // texts that can be read
    int (*pages_of)(int text) = nullptr; // 0: the newest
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
        ToggleSos,
        ToggleTarget,
        AcceptGroup,
        DeclineGroup,
        SetNick,
        Find,
        CloseFind,
        CallFound,
        AcceptCall,
        DeclineCall
    };
    Kind kind = Kind::None;
    std::string arg1;
    std::string arg2;
};

// What the knob EC11 and the button PAIR do on every screen: codes, comparing the digits, phrases, writing and reading
// texts, the menu. It only decides; chat_app.cpp acts and screen_view.cpp draws.
class HandheldUi {
public:
    UiAction step(const UiContext& ctx, int8_t enc_delta,
                  ButtonEvent enc_sw, ButtonEvent pair_btn);
    bool confirming_sos() const { return confirm_sos_; }
    uint16_t sos_confirm_left_ms(uint32_t now_ms) const;
    bool is_composing() const { return composing_; }
    bool naming() const { return naming_; } // the text is our nick
    bool dialing() const { return dialing_; }
    const std::string& dialed() const { return dialed_; }
    int pin_stage() const { return pin_stage_; }
    int pin_entered_count() const;
    char pin_wheel_char() const;
    bool pin_same_error() const { return pin_same_; }
    int menu_index() const { return menu_idx_; }
    bool reading() const { return reading_; }
    bool wants_texts() const { return reading_ || menu_idx_ == menu::Read; }
    int read_at() const { return read_at_; } // 0: the newest text
    int read_page() const { return read_page_; }
    void text_added() { if (reading_) ++read_at_; }
    void sent(); // the text has gone, until then it stays in the editor
    // For a radio with one button: the word for what a release would do.
    const char* hint(const UiContext& ctx, OneButton::Step step) const;
    bool can_go_back(const UiContext& ctx) const {
        return ctx.waiting_sas || !ctx.invite.empty() || ctx.call || composing_ || reading_ || dialing_ || ctx.find != chat::Search::State::Idle || ctx.mitm;
    }
    const std::string& compose_text() const { return compose_buf_; }
    int compose_index() const { return compose_idx_; }
    void reset_pin_entry();

private:
    UiAction enter_pin(bool setup, int8_t enc_delta, ButtonEvent enc_sw, ButtonEvent pair_btn);
    UiAction dial(int8_t enc_delta, ButtonEvent enc_sw, ButtonEvent pair_btn);
    UiAction text_done();
    bool confirm_sos_ = false;
    uint32_t sos_prompt_ms_ = 0;
    UiVaultState prev_vault_state_ = UiVaultState::Uninitialized;
    bool prev_e2ee_active_ = false;
    int pin_stage_ = 0; // 0 = PIN1 / Unlock PIN, 1 = Duress PIN2
    int pin_wheel_idx_ = 0;
    std::string pin1_;
    std::string pin2_;
    bool pin_same_ = false; // the second PIN was the same as the first
    int menu_idx_ = menu::PairNear; // until there is a pair
    bool composing_ = false, naming_ = false;
    bool dialing_ = false; // the number of a radio to be found
    std::string dialed_;
    int compose_idx_ = 1; // Starts on 'А'
    std::string compose_buf_;
    bool reading_ = false;
    int read_at_ = 0, read_page_ = 0;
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
bool hw_pair_pressed();
#endif

} // namespace peripherals
