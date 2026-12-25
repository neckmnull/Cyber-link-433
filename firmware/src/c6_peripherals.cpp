#include "c6_peripherals.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

#include "chat_protocol.h"

#ifdef ESP_PLATFORM
#include "driver/gpio.h"
#include "driver/ledc.h"
#include "esp_attr.h"
#include "freertos/FreeRTOS.h"
#include "hal/gpio_ll.h"
#include "hardware_profile_c6.h"
#endif

namespace peripherals {
namespace {

int wrap_index(int cur, int delta, int count) {
    if (count <= 0) return 0;
    int next = (cur + delta) % count;
    if (next < 0) next += count;
    return next;
}

} // namespace

int8_t QuadratureDecoder::update(bool a, bool b) {
    static constexpr int8_t table[16] = {
        0, -1, 1, 0,
        1, 0, 0, -1,
        -1, 0, 0, 1,
        0, 1, -1, 0
    };
    const uint8_t cur = static_cast<uint8_t>((a ? 2U : 0U) | (b ? 1U : 0U));
    if (prev_ab_ == 0xFF) {
        prev_ab_ = cur;
        return 0;
    }
    const int8_t step = table[((prev_ab_ << 2U) | cur) & 0x0FU];
    prev_ab_ = cur;
    accum_ = static_cast<int8_t>(accum_ + step);
    if (accum_ >= 4) {
        accum_ = 0;
        return 1;
    }
    if (accum_ <= -4) {
        accum_ = 0;
        return -1;
    }
    return 0;
}

void QuadratureDecoder::reset() {
    prev_ab_ = 0xFF;
    accum_ = 0;
}

ButtonTracker::ButtonTracker(uint32_t long_press_ms, uint32_t debounce_ms)
    : long_press_ms_(long_press_ms), debounce_ms_(debounce_ms) {}

ButtonEvent ButtonTracker::update(bool pressed, uint32_t now_ms) {
    if (pressed != last_raw_) {
        last_raw_ = pressed;
        last_change_ms_ = now_ms;
    }
    if (now_ms - last_change_ms_ >= debounce_ms_ && pressed != stable_pressed_) {
        stable_pressed_ = pressed;
        if (stable_pressed_) {
            pressed_at_ms_ = now_ms;
            long_fired_ = false;
        } else if (!long_fired_) {
            return ButtonEvent::ShortPress;
        }
    }
    if (stable_pressed_ && !long_fired_ && (now_ms - pressed_at_ms_ >= long_press_ms_)) {
        long_fired_ = true;
        return ButtonEvent::LongPress;
    }
    return ButtonEvent::None;
}

void AlertSequencer::trigger(AlertKind kind) {
    steps_.clear();
    index_ = 0;
    started_ = false;
    switch (kind) {
    case AlertKind::PodReady:
        steps_ = {{1046, true, 60}, {0, false, 40}, {1568, false, 80}};
        break;
    case AlertKind::PairStart:
        steps_ = {{880, true, 70}, {0, false, 50}, {1175, false, 70}};
        break;
    case AlertKind::SasConfirmed:
        steps_ = {{1046, true, 70}, {1319, false, 70}, {1568, true, 120}};
        break;
    case AlertKind::MsgReceived:
        steps_ = {{1397, true, 80}, {0, false, 40}, {1760, false, 70}};
        break;
    case AlertKind::AckDelivered:
        steps_ = {{1976, true, 45}};
        break;
    case AlertKind::TamperAlarm:
        steps_ = {{2400, true, 140}, {1400, false, 90}, {2400, true, 140}, {1400, false, 90}, {2400, true, 180}};
        break;
    }
}

AlertOutput AlertSequencer::tick(uint32_t now_ms) {
    if (steps_.empty()) return {};
    // The first step starts here: drawing the screen after trigger() takes longer than the step.
    if (!started_) {
        started_ = true;
        step_start_ms_ = now_ms;
    }
    while (index_ < steps_.size() && (now_ms - step_start_ms_ >= steps_[index_].duration_ms)) {
        step_start_ms_ += steps_[index_].duration_ms;
        ++index_;
    }
    if (index_ >= steps_.size()) {
        steps_.clear();
        return {};
    }
    AlertOutput out;
    out.tone_hz = stealth_silent_ ? 0 : steps_[index_].tone_hz;
    out.vibro_on = steps_[index_].vibro;
    out.step_ms = steps_[index_].duration_ms;
    return out;
}

uint8_t BatteryMonitor::percent_from_mv(int vbat_mv) {
    struct Point {
        int mv;
        int pct;
    };
    static constexpr Point kCurve[] = {
        {3000, 0},
        {3300, 3},
        {3500, 12},
        {3680, 32},
        {3850, 62},
        {4050, 88},
        {4180, 100}
    };
    if (vbat_mv <= kCurve[0].mv) return 0;
    constexpr size_t n = sizeof(kCurve) / sizeof(kCurve[0]);
    if (vbat_mv >= kCurve[n - 1].mv) return 100;
    for (size_t i = 1; i < n; ++i) {
        if (vbat_mv <= kCurve[i].mv) {
            const int span_mv = kCurve[i].mv - kCurve[i - 1].mv;
            const int span_pct = kCurve[i].pct - kCurve[i - 1].pct;
            const int delta = vbat_mv - kCurve[i - 1].mv;
            const int pct = kCurve[i - 1].pct + (delta * span_pct + span_mv / 2) / span_mv;
            return static_cast<uint8_t>(pct < 0 ? 0 : (pct > 100 ? 100 : pct));
        }
    }
    return 100;
}

BatteryReading BatteryMonitor::update(int adc_pin_mv, bool chrg_active_low) {
    BatteryReading r;
    if (adc_pin_mv < 400) {
        initialized_ = false;
        ema_mv_ = 0;
        low_battery_ = false;
        r.badge = "USB";
        last_ = r;
        return r;
    }

    const int raw_vbat_mv = adc_pin_mv * 2;
    if (!initialized_) {
        ema_mv_ = raw_vbat_mv;
        initialized_ = true;
    } else {
        ema_mv_ = (ema_mv_ * 3 + raw_vbat_mv) / 4;
    }

    r.present = true;
    r.vbat_mv = ema_mv_;
    r.percent = percent_from_mv(ema_mv_);
    r.charging = chrg_active_low;

    if (r.charging) {
        low_battery_ = false;
    } else if (ema_mv_ <= 3420) {
        low_battery_ = true;
    } else if (ema_mv_ >= 3520) {
        low_battery_ = false;
    }
    r.low_battery = low_battery_;

    const unsigned volts = static_cast<unsigned>(r.vbat_mv >= 0 ? r.vbat_mv / 1000 : 0);
    const unsigned centivolts = static_cast<unsigned>(r.vbat_mv >= 0 ? (r.vbat_mv % 1000) / 10 : 0);
    char buf[48];
    std::snprintf(buf, sizeof(buf), "%s%u%% %u.%02uV", r.charging ? "CHG " : r.low_battery ? "LOW " : "",
                  static_cast<unsigned>(r.percent), volts, centivolts);
    r.badge = buf;
    last_ = r;
    return r;
}

void HandheldUi::reset_pin_entry() {
    pin_stage_ = 0;
    pin_wheel_idx_ = 0;
    pin1_.clear();
    pin2_.clear();
    pin_same_ = false;
}

int HandheldUi::pin_entered_count() const {
    return static_cast<int>((pin_stage_ == 0 ? pin1_ : pin2_).size());
}

char HandheldUi::pin_wheel_char() const {
    return menu::pin_wheel[pin_wheel_idx_];
}

uint16_t HandheldUi::sos_confirm_left_ms(uint32_t now_ms) const {
    if (!confirm_sos_) return 0;
    const uint32_t elapsed = now_ms - sos_prompt_ms_;
    return elapsed < 5000 ? static_cast<uint16_t>(5000 - elapsed) : 0;
}

OneButton::Step OneButton::update(bool pressed, uint32_t now_ms) {
    if (pressed) {
        if (!down_) since_ = now_ms;
        down_ = true;
        const uint32_t ms = now_ms - since_;
        held_ = ms < 35 ? Step::None : ms < ok_ms ? Step::Next : ms < back_ms ? Step::Ok : ms < hold_ms ? Step::Back : Step::Hold;
        return Step::None;
    }
    const Step done = down_ ? held_ : Step::None;
    down_ = false;
    held_ = Step::None;
    return done;
}

const char* HandheldUi::hint(const UiContext& ctx, OneButton::Step step) const {
    const bool pin = ctx.vault_state == UiVaultState::Locked || ctx.vault_state == UiVaultState::Uninitialized;
    switch (step) {
    case OneButton::Step::Next: return "Дальше";
    case OneButton::Step::Ok:
        return pin || dialing_ ? "Ввести" : ctx.waiting_sas ? "Да" : !ctx.invite.empty() || ctx.call ? "Принять"
               : ctx.find == chat::Search::State::Found ? "Связать" : ctx.find == chat::Search::State::Silent ? "Ещё раз" : composing_ ? "Вставить" : reading_ ? "Дальше" : ctx.mitm ? "Пара 2.4 ГГц" : "Выбрать";
    case OneButton::Step::Back:
        return pin ? "Телефон" : ctx.waiting_sas ? "Нет" : !ctx.invite.empty() || ctx.call ? "Отказ" : composing_ || dialing_ ? "Стереть"
               : reading_ || ctx.mitm || ctx.find != chat::Search::State::Idle ? "Закрыть" : "Телефон";
    case OneButton::Step::Hold: return composing_ ? naming_ ? "Сохранить" : "Отправить" : ctx.waiting_sas || !ctx.invite.empty() || ctx.call || reading_ || dialing_ ? "Отпустите" : "SOS";
    case OneButton::Step::None: break;
    }
    return "";
}

void HandheldUi::sent() {
    composing_ = false;
    compose_buf_.clear();
}

// The digits are turned and pressed one by one. One PIN opens the radio; `setup`: two different ones make it ready.
UiAction HandheldUi::enter_pin(bool setup, int8_t enc_delta, ButtonEvent enc_sw, ButtonEvent pair_btn) {
    pin_wheel_idx_ = wrap_index(pin_wheel_idx_, enc_delta, menu::pin_wheel_count);
    std::string& target = pin_stage_ == 0 ? pin1_ : pin2_;
    const bool pressed = enc_sw == ButtonEvent::ShortPress, erase = pin_wheel_char() == '<';
    if (pair_btn == ButtonEvent::ShortPress || (pressed && erase)) {
        if (!target.empty()) target.pop_back();
        return {};
    }
    if (!pressed) return {};
    pin_same_ = false;
    target.push_back(pin_wheel_char());
    if (target.size() < 4) return {};
    if (setup && pin_stage_ == 0) {
        pin_stage_ = 1;
        pin_wheel_idx_ = 0;
        return {};
    }
    if (setup && pin2_ == pin1_) {
        pin_same_ = true;
        pin2_.clear();
        return {};
    }
    const UiAction act{setup ? UiAction::Kind::ProvisionPins : UiAction::Kind::UnlockPin, pin1_, pin2_};
    reset_pin_entry();
    return act;
}

// The number of a radio, turned like a PIN but shown. After the last digit the search begins.
UiAction HandheldUi::dial(int8_t enc_delta, ButtonEvent enc_sw, ButtonEvent pair_btn) {
    pin_wheel_idx_ = wrap_index(pin_wheel_idx_, enc_delta, menu::pin_wheel_count);
    const bool pressed = enc_sw == ButtonEvent::ShortPress;
    if (pair_btn == ButtonEvent::ShortPress || (pressed && pin_wheel_char() == '<')) {
        if (dialed_.empty()) dialing_ = false;
        else dialed_.pop_back();
    } else if (pressed) {
        dialed_.push_back(pin_wheel_char());
    }
    if (dialed_.size() < 4) return {};
    dialing_ = false;
    return {UiAction::Kind::Find, dialed_, ""};
}

// The end of writing: a text goes to the friend, a nick is kept here and may be empty.
UiAction HandheldUi::text_done() {
    if (naming_) return {UiAction::Kind::SetNick, compose_buf_, ""};
    if (!compose_buf_.empty()) return {UiAction::Kind::SendText, compose_buf_, ""};
    composing_ = false;
    return {};
}

UiAction HandheldUi::step(const UiContext& ctx, int8_t enc_delta,
                          ButtonEvent enc_sw, ButtonEvent pair_btn) {
    UiAction act;

    // Reset state cleanly across vault transitions and auto-focus menu on E2EE activation.
    if (ctx.vault_state != prev_vault_state_) {
        confirm_sos_ = false;
        prev_vault_state_ = ctx.vault_state;
        composing_ = reading_ = dialing_ = false;
        compose_buf_.clear();
        reset_pin_entry();
        if (ctx.vault_state == UiVaultState::Armed || ctx.vault_state == UiVaultState::DecoyMode) {
            menu_idx_ = ctx.e2ee_active ? 0 : menu::PairNear;
        }
    }
    if (ctx.e2ee_active && !prev_e2ee_active_ && !composing_ && !reading_) {
        menu_idx_ = 0;
    }
    prev_e2ee_active_ = ctx.e2ee_active;

    if (ctx.vault_state == UiVaultState::Zeroized) {
        return act;
    }

    const bool pin_screen = ctx.vault_state == UiVaultState::Locked || ctx.vault_state == UiVaultState::Uninitialized;
    const bool sos_control = pin_screen || (!ctx.waiting_sas && ctx.invite.empty() && !ctx.call && !composing_ && !reading_ && !dialing_);
    if (!sos_control || ctx.sos || ctx.now_ms - sos_prompt_ms_ >= 5000) confirm_sos_ = false;
    if (confirm_sos_ && (enc_delta || pair_btn != ButtonEvent::None || enc_sw == ButtonEvent::ShortPress)) {
        confirm_sos_ = false;
        return act;
    }
    if (sos_control && enc_sw == ButtonEvent::LongPress && !enc_delta && pair_btn == ButtonEvent::None) {
        const bool there = pin_screen || menu_idx_ == menu::Sos;
        if (!pin_screen) menu_idx_ = menu::Sos;
        if (ctx.sos && !there) return act; // only shows it: a running call for help is not ended from somewhere else
        if (ctx.sos || confirm_sos_) {
            confirm_sos_ = false;
            act.kind = UiAction::Kind::ToggleSos;
        } else {
            confirm_sos_ = true;
            sos_prompt_ms_ = ctx.now_ms;
        }
        return act;
    }

    // A radio without the knob: the PIN is entered on the phone.
    if (pin_screen && pair_btn == ButtonEvent::LongPress) {
        act.kind = UiAction::Kind::ToggleWifi;
        return act;
    }

    if (pin_screen) return enter_pin(ctx.vault_state == UiVaultState::Uninitialized, enc_delta, enc_sw, pair_btn);

    if (ctx.waiting_sas) {
        if (enc_sw == ButtonEvent::ShortPress) {
            act.kind = UiAction::Kind::ConfirmSas;
        } else if (pair_btn == ButtonEvent::ShortPress) {
            act.kind = UiAction::Kind::CancelPair;
        }
        return act;
    }

    if (!ctx.invite.empty() && (enc_sw == ButtonEvent::ShortPress || pair_btn == ButtonEvent::ShortPress)) {
        act.kind = enc_sw == ButtonEvent::ShortPress ? UiAction::Kind::AcceptGroup : UiAction::Kind::DeclineGroup;
        return act;
    }

    if (ctx.call && (enc_sw == ButtonEvent::ShortPress || pair_btn == ButtonEvent::ShortPress)) {
        act.kind = enc_sw == ButtonEvent::ShortPress ? UiAction::Kind::AcceptCall : UiAction::Kind::DeclineCall;
        return act;
    }

    if (dialing_) return dial(enc_delta, enc_sw, pair_btn);

    if (ctx.find != chat::Search::State::Idle && !composing_ && !reading_) {
        if (pair_btn == ButtonEvent::ShortPress) act.kind = UiAction::Kind::CloseFind;
        else if (enc_sw != ButtonEvent::ShortPress) return act;
        else if (ctx.find == chat::Search::State::Found) act.kind = UiAction::Kind::CallFound;
        else if (ctx.find == chat::Search::State::Silent) act = {UiAction::Kind::Find, ctx.find_number, ""};
        return act;
    }

    // The texts on the screen of the radio, page after page, the newest first.
    if (reading_) {
        const auto pages = [&] { return ctx.pages_of ? ctx.pages_of(read_at_) : 1; };
        const bool next = enc_sw == ButtonEvent::ShortPress;
        if (pair_btn == ButtonEvent::ShortPress || read_at_ >= ctx.read_total) reading_ = false;
        for (int steps = next ? 1 : enc_delta; steps > 0 && reading_; --steps) {
            if (read_page_ + 1 < pages()) ++read_page_;
            else if (read_at_ + 1 < ctx.read_total) ++read_at_, read_page_ = 0;
            else if (next) reading_ = false;
        }
        for (int steps = next ? 0 : enc_delta; steps < 0 && reading_; ++steps) {
            if (read_page_ > 0) --read_page_;
            else if (read_at_ > 0) --read_at_, read_page_ = std::max(0, pages() - 1);
        }
        return act;
    }

    if (composing_) {
        const auto& keys = naming_ ? menu::nick_keys : menu::text_keys;
        if (enc_delta != 0) {
            compose_idx_ = wrap_index(compose_idx_, enc_delta, keys.stops());
        }
        if (pair_btn == ButtonEvent::ShortPress) {
            if (!chat::pop_utf8_codepoint(compose_buf_)) composing_ = false;
            return act;
        }
        if (enc_sw == ButtonEvent::LongPress) return text_done();
        if (enc_sw == ButtonEvent::ShortPress) {
            if (compose_idx_ == keys.erase()) {
                if (!chat::pop_utf8_codepoint(compose_buf_)) composing_ = false;
            } else if (compose_idx_ == keys.send()) {
                return text_done();
            } else if (compose_buf_.size() + std::strlen(keys.letter[compose_idx_]) <= (naming_ ? chat::max_nick : 160)) {
                compose_buf_ += keys.letter[compose_idx_];
            }
        }
        return act;
    }

    if (ctx.mitm) { // the alarm offers to pair again at arm's length
        if (enc_sw == ButtonEvent::ShortPress) act.kind = UiAction::Kind::PairProximity;
        else if (pair_btn == ButtonEvent::ShortPress) act.kind = UiAction::Kind::CancelPair;
        return act;
    }

    if (pair_btn == ButtonEvent::ShortPress) {
        act.kind = UiAction::Kind::PairProximity;
        return act;
    }
    if (pair_btn == ButtonEvent::LongPress) {
        act.kind = UiAction::Kind::ToggleSilent;
        return act;
    }

    if (enc_delta != 0) {
        menu_idx_ = wrap_index(menu_idx_, enc_delta, menu::Count - (ctx.group.empty() ? 1 : 0));
    }
    if (enc_sw == ButtonEvent::ShortPress) {
        using Kind = UiAction::Kind;
        switch (menu_idx_) {
        case menu::Write:
        case menu::Nick:
            composing_ = true;
            naming_ = menu_idx_ == menu::Nick;
            compose_buf_ = naming_ ? ctx.nick : "";
            compose_idx_ = naming_ ? 10 : 1; // 'A' and 'А'
            break;
        case menu::Find:
            dialing_ = true;
            dialed_.clear();
            pin_wheel_idx_ = 0;
            break;
        case menu::Read:
            reading_ = ctx.read_total > 0;
            read_at_ = read_page_ = 0;
            break;
        case menu::PairNear: act.kind = Kind::PairProximity; break;
        case menu::PairRadio: act.kind = Kind::PairRadio; break;
        case menu::Wifi: act.kind = Kind::ToggleWifi; break;
        case menu::Pod: act.kind = Kind::HotSwapPod; break;
        case menu::Sound: act.kind = Kind::ToggleSilent; break;
        case menu::Lock: act.kind = Kind::Lock; break;
        case menu::Phone: act.kind = Kind::ShowQr; break;
        case menu::Range: act.kind = Kind::ToggleRange; break;
        case menu::Target: act.kind = Kind::ToggleTarget; break;
        case menu::Sos: break; // only a long press
        default:
            act.kind = Kind::SendText;
            act.arg1 = menu::phrase[menu_idx_];
        }
    }
    return act;
}

#ifdef ESP_PLATFORM
namespace {
QuadratureDecoder hw_enc;
ButtonTracker hw_sw(1000, 35);
ButtonTracker hw_pair(1500, 35);
uint16_t active_tone = 0;
bool hw_ready = false;
} // namespace

// Edges are counted in an interrupt: the main loop runs every 20 ms and would miss a fast turn.
static const DRAM_ATTR int8_t kIsrQuadTable[16] = {
    0, -1, 1, 0,
    1, 0, 0, -1,
    -1, 0, 0, 1,
    0, 1, -1, 0
};
static DRAM_ATTR uint8_t enc_isr_prev = 0xFF;
static DRAM_ATTR int8_t enc_isr_sub = 0;
static DRAM_ATTR int32_t enc_isr_detents = 0;
static portMUX_TYPE enc_isr_mux = portMUX_INITIALIZER_UNLOCKED;
static bool enc_isr_active = false;

static void IRAM_ATTR enc_gpio_isr(void*) {
    const uint8_t a = gpio_ll_get_level(&GPIO, static_cast<gpio_num_t>(RED_ENC_A_GPIO)) ? 2U : 0U;
    const uint8_t b = gpio_ll_get_level(&GPIO, static_cast<gpio_num_t>(RED_ENC_B_GPIO)) ? 1U : 0U;
    const uint8_t cur = static_cast<uint8_t>(a | b);
    portENTER_CRITICAL_ISR(&enc_isr_mux);
    if (enc_isr_prev != 0xFF) {
        const int8_t step = kIsrQuadTable[((enc_isr_prev << 2U) | cur) & 0x0FU];
        enc_isr_sub = static_cast<int8_t>(enc_isr_sub + step);
        if (enc_isr_sub >= 4) {
            enc_isr_sub = 0;
            if (enc_isr_detents < 127) {
                ++enc_isr_detents;
            }
        } else if (enc_isr_sub <= -4) {
            enc_isr_sub = 0;
            if (enc_isr_detents > -127) {
                --enc_isr_detents;
            }
        }
    }
    enc_isr_prev = cur;
    portEXIT_CRITICAL_ISR(&enc_isr_mux);
}

bool hw_init() {
    // Passive buzzer on LEDC_TIMER_1 / LEDC_CHANNEL_1 (LEDC_TIMER_0 is owned by ST7789 backlight).
    ledc_timer_config_t timer = {};
    timer.speed_mode = LEDC_LOW_SPEED_MODE;
    timer.duty_resolution = LEDC_TIMER_10_BIT;
    timer.timer_num = LEDC_TIMER_1;
    timer.freq_hz = 2000;
    timer.clk_cfg = LEDC_AUTO_CLK;
    if (ledc_timer_config(&timer) != ESP_OK) return false;

    ledc_channel_config_t chan = {};
    chan.gpio_num = RED_BUZZER_GPIO;
    chan.speed_mode = LEDC_LOW_SPEED_MODE;
    chan.channel = LEDC_CHANNEL_1;
    chan.timer_sel = LEDC_TIMER_1;
    chan.duty = 0;
    if (ledc_channel_config(&chan) != ESP_OK) return false;

    gpio_config_t out_cfg = {};
    out_cfg.pin_bit_mask = (1ULL << RED_VIBRO_GPIO);
    out_cfg.mode = GPIO_MODE_OUTPUT;
    gpio_config(&out_cfg);
    gpio_set_level(static_cast<gpio_num_t>(RED_VIBRO_GPIO), 0);

    gpio_reset_pin(static_cast<gpio_num_t>(RED_ENC_A_GPIO));
    gpio_reset_pin(static_cast<gpio_num_t>(RED_ENC_SW_GPIO));

    gpio_config_t in_cfg = {};
    in_cfg.pin_bit_mask = (1ULL << RED_ENC_A_GPIO) | (1ULL << RED_ENC_B_GPIO) |
                          (1ULL << RED_ENC_SW_GPIO) | (1ULL << RED_PAIR_BTN_GPIO);
#if RED_BAT_CHRG_GPIO >= 0
    in_cfg.pin_bit_mask |= (1ULL << RED_BAT_CHRG_GPIO);
#endif
    in_cfg.mode = GPIO_MODE_INPUT;
    in_cfg.pull_up_en = GPIO_PULLUP_ENABLE;
    gpio_config(&in_cfg);

    const uint8_t init_a = gpio_get_level(static_cast<gpio_num_t>(RED_ENC_A_GPIO)) ? 2U : 0U;
    const uint8_t init_b = gpio_get_level(static_cast<gpio_num_t>(RED_ENC_B_GPIO)) ? 1U : 0U;
    portENTER_CRITICAL(&enc_isr_mux);
    enc_isr_prev = static_cast<uint8_t>(init_a | init_b);
    enc_isr_sub = 0;
    enc_isr_detents = 0;
    portEXIT_CRITICAL(&enc_isr_mux);
    enc_isr_active = false;

    gpio_set_intr_type(static_cast<gpio_num_t>(RED_ENC_A_GPIO), GPIO_INTR_ANYEDGE);
    gpio_set_intr_type(static_cast<gpio_num_t>(RED_ENC_B_GPIO), GPIO_INTR_ANYEDGE);
    const esp_err_t isr_rc = gpio_install_isr_service(0);
    if (isr_rc == ESP_OK || isr_rc == ESP_ERR_INVALID_STATE) {
        if (gpio_isr_handler_add(static_cast<gpio_num_t>(RED_ENC_A_GPIO), enc_gpio_isr, nullptr) == ESP_OK &&
            gpio_isr_handler_add(static_cast<gpio_num_t>(RED_ENC_B_GPIO), enc_gpio_isr, nullptr) == ESP_OK) {
            enc_isr_active = true;
        } else {
            gpio_isr_handler_remove(static_cast<gpio_num_t>(RED_ENC_A_GPIO));
            gpio_isr_handler_remove(static_cast<gpio_num_t>(RED_ENC_B_GPIO));
            gpio_set_intr_type(static_cast<gpio_num_t>(RED_ENC_A_GPIO), GPIO_INTR_DISABLE);
            gpio_set_intr_type(static_cast<gpio_num_t>(RED_ENC_B_GPIO), GPIO_INTR_DISABLE);
        }
    } else {
        gpio_set_intr_type(static_cast<gpio_num_t>(RED_ENC_A_GPIO), GPIO_INTR_DISABLE);
        gpio_set_intr_type(static_cast<gpio_num_t>(RED_ENC_B_GPIO), GPIO_INTR_DISABLE);
    }

    hw_ready = true;
    return true;
}

void hw_apply_alert(const AlertOutput& out) {
    if (!hw_ready) return;
    gpio_set_level(static_cast<gpio_num_t>(RED_VIBRO_GPIO), out.vibro_on ? 1 : 0);
    if (out.tone_hz == active_tone) return;
    active_tone = out.tone_hz;
    if (active_tone == 0) {
        ledc_stop(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_1, 0);
    } else if (ledc_set_freq(LEDC_LOW_SPEED_MODE, LEDC_TIMER_1, active_tone) == ESP_OK) {
        ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_1, 512);
        ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_1);
    }
}

void hw_poll_inputs(uint32_t now_ms, int8_t& enc_delta_out,
                    ButtonEvent& enc_sw_out, ButtonEvent& pair_btn_out) {
    if (!hw_ready) {
        enc_delta_out = 0;
        enc_sw_out = ButtonEvent::None;
        pair_btn_out = ButtonEvent::None;
        return;
    }
    if (enc_isr_active) {
        int32_t detents = 0;
        portENTER_CRITICAL(&enc_isr_mux);
        detents = enc_isr_detents;
        enc_isr_detents = 0;
        portEXIT_CRITICAL(&enc_isr_mux);
        if (detents > 16) detents = 16;
        if (detents < -16) detents = -16;
        enc_delta_out = static_cast<int8_t>(detents);
    } else {
        const bool a = gpio_get_level(static_cast<gpio_num_t>(RED_ENC_A_GPIO)) != 0;
        const bool b = gpio_get_level(static_cast<gpio_num_t>(RED_ENC_B_GPIO)) != 0;
        enc_delta_out = hw_enc.update(a, b);
    }
    const bool sw = gpio_get_level(static_cast<gpio_num_t>(RED_ENC_SW_GPIO)) == 0;
    const bool pair = gpio_get_level(static_cast<gpio_num_t>(RED_PAIR_BTN_GPIO)) == 0;
    enc_sw_out = hw_sw.update(sw, now_ms);
    pair_btn_out = hw_pair.update(pair, now_ms);
}

bool hw_pair_pressed() {
    return hw_ready && gpio_get_level(static_cast<gpio_num_t>(RED_PAIR_BTN_GPIO)) == 0;
}

bool hw_is_charging() {
#if RED_BAT_CHRG_GPIO >= 0
    if (!hw_ready) return false;
    return gpio_get_level(static_cast<gpio_num_t>(RED_BAT_CHRG_GPIO)) == 0;
#else
    return false;
#endif
}
#endif

} // namespace peripherals
