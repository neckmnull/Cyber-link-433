#include "c6_peripherals.h"

#include <cstdio>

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

bool pop_last_utf8(std::string& s) {
    if (s.empty()) return false;
    while (!s.empty() && (static_cast<unsigned char>(s.back()) & 0xC0U) == 0x80U) {
        s.pop_back();
    }
    if (!s.empty()) s.pop_back();
    return true;
}

std::string utf8_tail_codepoints(const std::string& s, size_t max_cp) {
    std::vector<size_t> starts;
    for (size_t i = 0; i < s.size(); ++i) {
        if ((static_cast<unsigned char>(s[i]) & 0xC0U) != 0x80U) starts.push_back(i);
    }
    if (starts.size() <= max_cp) return s;
    return s.substr(starts[starts.size() - max_cp]);
}

constexpr char kPinWheel[] = "0123456789<";
constexpr int kPinWheelCount = 11;

constexpr const char* kQuickMessages[] = {
    "На связи, ОК",
    "Принял +",
    "Жду на точке",
    "Выдвигаюсь",
    "Нужна помощь!",
    "Проверка связи 433"
};
constexpr int kQuickMsgCount = 6;
constexpr int kMenuItemCount = 16;

constexpr const char* kComposeGlyphs[] = {
    " ", "А", "Б", "В", "Г", "Д", "Е", "Ё", "Ж", "З", "И", "Й", "К", "Л", "М", "Н", "О", "П",
    "Р", "С", "Т", "У", "Ф", "Х", "Ц", "Ч", "Ш", "Щ", "Ъ", "Ы", "Ь", "Э", "Ю", "Я",
    "0", "1", "2", "3", "4", "5", "6", "7", "8", "9", ".", ",", "!", "?", "-", "<", ">"
};
constexpr int kComposeGlyphCount = static_cast<int>(sizeof(kComposeGlyphs) / sizeof(kComposeGlyphs[0]));

std::string pad4(const std::string& digits, bool mask) {
    std::string out;
    for (size_t i = 0; i < 4; ++i) {
        if (i < digits.size()) out.push_back(mask ? '*' : digits[i]);
        else out.push_back('_');
    }
    return out;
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
        r.present = false;
        r.charging = false;
        r.low_battery = false;
        r.vbat_mv = 0;
        r.percent = 0;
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
    if (r.charging) {
        std::snprintf(buf, sizeof(buf), "CHG %u%% %u.%02uV",
                      static_cast<unsigned>(r.percent), volts, centivolts);
    } else if (r.low_battery) {
        std::snprintf(buf, sizeof(buf), "LOW %u%% %u.%02uV",
                      static_cast<unsigned>(r.percent), volts, centivolts);
    } else {
        std::snprintf(buf, sizeof(buf), "%u%% %u.%02uV",
                      static_cast<unsigned>(r.percent), volts, centivolts);
    }
    r.badge = buf;
    last_ = r;
    return r;
}

std::string BatteryMonitor::format_header_line(uint8_t node_id, const BatteryReading& reading) {
    char prefix[32];
    std::snprintf(prefix, sizeof(prefix), "Cyber-Link #%u ", static_cast<unsigned>(node_id));
    if (!reading.present) {
        return std::string(prefix) + "ПИТ: USB";
    }
    // Keep total <= 28 glyphs on ST7789 172px portrait (6px per glyph).
    std::string line = std::string(prefix) + reading.badge;
    if (line.size() > 28) {
        char compact[64];
        const unsigned volts = static_cast<unsigned>(reading.vbat_mv >= 0 ? reading.vbat_mv / 1000 : 0);
        const unsigned decivolts = static_cast<unsigned>(reading.vbat_mv >= 0 ? (reading.vbat_mv % 1000) / 100 : 0);
        std::snprintf(compact, sizeof(compact), "Cyber-Link #%u %s%u%% %u.%uV",
                      static_cast<unsigned>(node_id),
                      reading.charging ? "+" : (reading.low_battery ? "!" : ""),
                      static_cast<unsigned>(reading.percent), volts, decivolts);
        return compact;
    }
    return line;
}

void HandheldUi::reset_pin_entry() {
    pin_stage_ = 0;
    pin_wheel_idx_ = 0;
    pin1_.clear();
    pin2_.clear();
    pin_error_.clear();
}

UiAction HandheldUi::step(const UiContext& ctx, int8_t enc_delta,
                          ButtonEvent enc_sw, ButtonEvent pair_btn) {
    UiAction act;

    // Reset state cleanly across vault transitions and auto-focus menu on E2EE activation.
    if (ctx.vault_state != prev_vault_state_) {
        confirm_sos_ = false;
        prev_vault_state_ = ctx.vault_state;
        composing_ = false;
        compose_buf_.clear();
        reset_pin_entry();
        if (ctx.vault_state == UiVaultState::Armed || ctx.vault_state == UiVaultState::DecoyMode) {
            menu_idx_ = ctx.e2ee_active ? 0 : 7;
        }
    }
    if (ctx.e2ee_active && !prev_e2ee_active_ && !composing_) {
        menu_idx_ = 0;
    }
    prev_e2ee_active_ = ctx.e2ee_active;

    if (ctx.vault_state == UiVaultState::Zeroized) {
        return act;
    }

    const bool pin_screen = ctx.vault_state == UiVaultState::Locked || ctx.vault_state == UiVaultState::Uninitialized;
    const bool sos_control = pin_screen || (!ctx.waiting_sas && !composing_ && menu_idx_ == 15);
    if (!sos_control || ctx.sos || ctx.now_ms - sos_prompt_ms_ >= 5000) confirm_sos_ = false;
    if (confirm_sos_ && (enc_delta || pair_btn != ButtonEvent::None || enc_sw == ButtonEvent::ShortPress)) {
        confirm_sos_ = false;
        return act;
    }
    if (sos_control && enc_sw == ButtonEvent::LongPress && !enc_delta && pair_btn == ButtonEvent::None) {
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
    if ((ctx.vault_state == UiVaultState::Uninitialized || ctx.vault_state == UiVaultState::Locked) &&
        pair_btn == ButtonEvent::LongPress) {
        act.kind = UiAction::Kind::ToggleWifi;
        return act;
    }

    // 1. Boot-time PIN provisioning (Normal PIN + Duress PIN) without PC.
    if (ctx.vault_state == UiVaultState::Uninitialized) {
        if (enc_delta != 0) {
            pin_wheel_idx_ = wrap_index(pin_wheel_idx_, enc_delta, kPinWheelCount);
        }
        std::string& target = (pin_stage_ == 0) ? pin1_ : pin2_;
        if (pair_btn == ButtonEvent::ShortPress) {
            if (!target.empty()) target.pop_back();
            return act;
        }
        if (enc_sw == ButtonEvent::ShortPress) {
            const char ch = kPinWheel[pin_wheel_idx_];
            if (ch == '<') {
                if (!target.empty()) target.pop_back();
            } else if (target.size() < 4) {
                pin_error_.clear();
                target.push_back(ch);
                if (target.size() == 4) {
                    if (pin_stage_ == 0) {
                        pin_stage_ = 1;
                        pin2_.clear();
                        pin_wheel_idx_ = 0;
                    } else if (pin2_ == pin1_) {
                        pin_error_ = "ДУР!=PIN1";
                        pin2_.clear();
                    } else {
                        act.kind = UiAction::Kind::ProvisionPins;
                        act.arg1 = pin1_;
                        act.arg2 = pin2_;
                        reset_pin_entry();
                        return act;
                    }
                }
            }
        }
        return act;
    }

    // 2. Normal boot masked PIN unlock.
    if (ctx.vault_state == UiVaultState::Locked) {
        if (enc_delta != 0) {
            pin_wheel_idx_ = wrap_index(pin_wheel_idx_, enc_delta, kPinWheelCount);
        }
        if (pair_btn == ButtonEvent::ShortPress) {
            if (!pin1_.empty()) pin1_.pop_back();
            return act;
        }
        if (enc_sw == ButtonEvent::ShortPress) {
            const char ch = kPinWheel[pin_wheel_idx_];
            if (ch == '<') {
                if (!pin1_.empty()) pin1_.pop_back();
            } else if (pin1_.size() < 4) {
                pin1_.push_back(ch);
                if (pin1_.size() == 4) {
                    act.kind = UiAction::Kind::UnlockPin;
                    act.arg1 = pin1_;
                    pin1_.clear();
                    pin_wheel_idx_ = 0;
                    return act;
                }
            }
        }
        return act;
    }

    // 3. Zero-TOFU 6-digit SAS verification prompt.
    if (ctx.waiting_sas) {
        if (enc_sw == ButtonEvent::ShortPress) {
            act.kind = UiAction::Kind::ConfirmSas;
        } else if (pair_btn == ButtonEvent::ShortPress) {
            act.kind = UiAction::Kind::CancelPair;
        }
        return act;
    }

    // 4. Rotary Cyrillic/ASCII Text Composer.
    if (composing_) {
        if (enc_delta != 0) {
            compose_idx_ = wrap_index(compose_idx_, enc_delta, kComposeGlyphCount);
        }
        if (pair_btn == ButtonEvent::ShortPress) {
            if (!pop_last_utf8(compose_buf_)) {
                composing_ = false;
            }
            return act;
        }
        if (enc_sw == ButtonEvent::LongPress) {
            if (!compose_buf_.empty()) {
                act.kind = UiAction::Kind::SendText;
                act.arg1 = compose_buf_;
                compose_buf_.clear();
            }
            composing_ = false;
            return act;
        }
        if (enc_sw == ButtonEvent::ShortPress) {
            const std::string glyph = kComposeGlyphs[compose_idx_];
            if (glyph == "<") {
                if (!pop_last_utf8(compose_buf_)) composing_ = false;
            } else if (glyph == ">") {
                if (!compose_buf_.empty()) {
                    act.kind = UiAction::Kind::SendText;
                    act.arg1 = compose_buf_;
                    compose_buf_.clear();
                }
                composing_ = false;
            } else if (compose_buf_.size() + glyph.size() <= 160) {
                compose_buf_ += glyph;
            }
        }
        return act;
    }

    // 5. Active Tactical Carousel Menu + Dedicated PAIR/BOOT button shortcuts.
    if (pair_btn == ButtonEvent::ShortPress) {
        act.kind = UiAction::Kind::PairProximity;
        return act;
    }
    if (pair_btn == ButtonEvent::LongPress) {
        act.kind = UiAction::Kind::ToggleSilent;
        return act;
    }

    if (enc_delta != 0) {
        menu_idx_ = wrap_index(menu_idx_, enc_delta, kMenuItemCount);
    }
    if (enc_sw == ButtonEvent::ShortPress) {
        if (menu_idx_ >= 0 && menu_idx_ < kQuickMsgCount) {
            act.kind = UiAction::Kind::SendText;
            act.arg1 = kQuickMessages[menu_idx_];
        } else if (menu_idx_ == 6) {
            composing_ = true;
            compose_buf_.clear();
            compose_idx_ = 1; // 'А'
        } else if (menu_idx_ == 7) {
            act.kind = UiAction::Kind::PairProximity;
        } else if (menu_idx_ == 8) {
            act.kind = UiAction::Kind::PairRadio;
        } else if (menu_idx_ == 9) {
            act.kind = UiAction::Kind::ToggleWifi;
        } else if (menu_idx_ == 10) {
            act.kind = UiAction::Kind::HotSwapPod;
        } else if (menu_idx_ == 11) {
            act.kind = UiAction::Kind::ToggleSilent;
        } else if (menu_idx_ == 12) {
            act.kind = UiAction::Kind::Lock;
        } else if (menu_idx_ == 13) {
            act.kind = UiAction::Kind::ShowQr;
        } else if (menu_idx_ == 14) {
            act.kind = UiAction::Kind::ToggleRange;
        }
    }
    return act;
}

std::string HandheldUi::footer_line(const UiContext& ctx) const {
    if (confirm_sos_ && !ctx.sos && ctx.now_ms - sos_prompt_ms_ < 5000) return "Включить SOS? ещё раз удерж. OK";
    if (ctx.vault_state == UiVaultState::Zeroized) {
        return "КЛЮЧИ СТЁРТЫ: перезагрузка";
    }
    if (ctx.vault_state == UiVaultState::Uninitialized) {
        const char sym = kPinWheel[pin_wheel_idx_];
        if (pin_stage_ == 0) {
            return "PIN1:[" + pad4(pin1_, false) + "] в:" + sym + " OK=ввод";
        }
        if (!pin_error_.empty() && pin2_.empty()) {
            return pin_error_ + "! выб:" + sym + " OK=ввод";
        }
        return "ДУР:[" + pad4(pin2_, false) + "] в:" + sym + " OK=ввод";
    }
    if (ctx.vault_state == UiVaultState::Locked) {
        const char sym = kPinWheel[pin_wheel_idx_];
        return "PIN:[" + pad4(pin1_, true) + "] " + sym + (ctx.sos ? " стоп SOS:долг.OK" : " SOS:долг.OK");
    }
    if (ctx.waiting_sas) {
        return "SAS " + ctx.sas_code + ": OK=да PAIR=нет";
    }
    if (composing_) {
        const std::string glyph = kComposeGlyphs[compose_idx_];
        const std::string disp = (glyph == " ") ? "_" : glyph;
        return "Т:" + utf8_tail_codepoints(compose_buf_, 10) + "[" + disp + "] >отп <ст";
    }
    if (menu_idx_ >= 0 && menu_idx_ < kQuickMsgCount) {
        return std::string("> ") + kQuickMessages[menu_idx_] + " [OK]";
    }
    switch (menu_idx_) {
    case 6: return "[Набор текста...] [OK]";
    case 7: return "[Спарить 2.4 ГГц] [OK]";
    case 8: return "[Спарить 433 МГц] [OK]";
    case 9: return ctx.wifi_ap_on ? "[Wi-Fi чат: ВКЛ] [OK]" : "[Wi-Fi чат: ВЫКЛ] [OK]";
    case 10: return "[Смена Radio Pod] [OK]";
    case 11: return ctx.stealth_silent ? "[Звук: ТИХИЙ] [OK]" : "[Звук: ВКЛ] [OK]";
    case 12: return "[Заблокировать] [OK]";
    case 13: return "[QR для телефона] [OK]";
    case 14: return ctx.range_far ? "[Дальность: БОЛЬШЕ] [OK]" : "[Дальность: ОБЫЧ] [OK]";
    case 15: return ctx.sos ? "[Стоп SOS] удерж. OK" : "[Открытый SOS] удерж. OK";
    default: break;
    }
    return "Готов";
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
