#include "tamper_guard.h"

#include <algorithm>
#include <cmath>

#ifdef ESP_PLATFORM
#include "driver/gpio.h"
#include "driver/temperature_sensor.h"
#include "esp_adc/adc_cali.h"
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_log.h"
#include "esp_rom_sys.h"
#include "hardware_profile_c6.h"
#endif

namespace tamper {

const char* cold_status_name(ColdStatus status) {
    switch (status) {
    case ColdStatus::ArmedOk: return "ARMED_OK [1,0]";
    case ColdStatus::ColdWireCut: return "COLD_WIRE_CUT [1,1]";
    case ColdStatus::ColdBatteryRemoved: return "CR2032_REMOVED [0,0]";
    case ColdStatus::WeakCell: return "CR2032_LOW";
    case ColdStatus::HighLatchFault: return "LATCH_HIGH";
    case ColdStatus::ColdLatchFault: return "LATCH_FAULT [0,1]";
    }
    return "UNKNOWN";
}

const char* live_event_name(LiveEvent ev) {
    switch (ev) {
    case LiveEvent::SupplySag: return "SUPPLY_LOW";
    case LiveEvent::WeakCell: return "CR2032_LOW";
    case LiveEvent::None: return "OK";
    case LiveEvent::PanicButton: return "PANIC_BUTTON";
    case LiveEvent::LiveWireOpen: return "MESH_WIRE_OPEN";
    case LiveEvent::LiveBridgeOrThermal: return "MESH_BRIDGE_OR_THERMAL";
    }
    return "UNKNOWN";
}

ColdStatus evaluate_cold_latch_mv(int io1_mv) {
    if (io1_mv < 300) return ColdStatus::ColdBatteryRemoved;
    // 2.45/3 V gives ~996 mV on IO1. Below 300 mV the latch has lost its token.
    if (io1_mv <= 1030) return ColdStatus::WeakCell;
    if (io1_mv <= 1440) return ColdStatus::ArmedOk;
    if (io1_mv >= 1520) return ColdStatus::ColdWireCut;
    return ColdStatus::HighLatchFault;
}

Guard::Guard(bool lab_mode) : lab_mode_(lab_mode) {}

bool Guard::calibrate(int io0_mv, float die_temp_c) {
    if (io0_mv <= panic_threshold_mv + 100 || io0_mv >= open_threshold_mv - 50) {
        return false;
    }
    const float v = static_cast<float>(io0_mv);
    const float denom = static_cast<float>(vdd_mv) - v;
    if (denom <= 10.0f) return false;
    const float r_total = r_ref_ohm * (v / denom);
    const float r_wire = std::max(0.0f, r_total - r_base_ohm);
    if (r_wire > 25000.0f) return false;
    cal_.valid = true;
    cal_.v_nom_mv = io0_mv;
    cal_.t_cal_c = die_temp_c;
    cal_.r_wire_ohm = r_wire;
    return true;
}

bool Guard::learn_latch(int armed_mv) {
    if (armed_mv < 400 || armed_mv > 1440) return false;
    latch_mv_ = armed_mv;
    latch_known_ = true;
    return true;
}

int Guard::expected_mv(float die_temp_c) const {
    if (!cal_.valid) return cal_.v_nom_mv;
    const float dt = die_temp_c - cal_.t_cal_c;
    const float r_wire_t = std::max(0.0f, cal_.r_wire_ohm * (1.0f + copper_tcr_per_c * dt));
    const float r_total = r_base_ohm + r_wire_t;
    const float v = static_cast<float>(vdd_mv) * (r_total / (r_ref_ohm + r_total));
    return static_cast<int>(std::lround(v));
}

LiveEvent Guard::evaluate_live(int io0_mv, float die_temp_c, Supply battery) const {
    if (io0_mv < panic_threshold_mv) return LiveEvent::PanicButton;
    if (io0_mv > open_threshold_mv) return LiveEvent::LiveWireOpen;
    if (!cal_.valid) return LiveEvent::None;
    const int exp_mv = expected_mv(die_temp_c);
    const int tol = std::max(bridge_min_tolerance_mv,
                             static_cast<int>(std::lround(static_cast<float>(exp_mv) * bridge_tolerance_ratio)));
    // Allow normal drift first. A drop beyond 10% needs independent evidence of low VBAT.
    if (std::abs(io0_mv - exp_mv) <= tol) return LiveEvent::None;
    if (io0_mv < exp_mv && (100 * io0_mv >= 90 * exp_mv ||
        (battery.present && battery.vbat_mv > 0 && battery.vbat_mv < 3400))) return LiveEvent::SupplySag;
    return LiveEvent::LiveBridgeOrThermal;
}

LiveEvent Guard::sample(int io0_mv, int io1_mv, float die_temp_c, Supply battery) const {
    const LiveEvent live = evaluate_live(io0_mv, die_temp_c, battery);
    if (live != LiveEvent::None) return live; // a weak cell never masks an open wire or PANIC
    if (scaled_latch_mv(io1_mv) <= 1030) return LiveEvent::WeakCell;
    return LiveEvent::None;
}

bool Guard::should_zeroize(LiveEvent ev) const {
    if (ev == LiveEvent::SupplySag || ev == LiveEvent::WeakCell) return false;
    if (ev == LiveEvent::None) return false;
    if (ev == LiveEvent::PanicButton && cal_.valid) return true;
    return !lab_mode_;
}

LiveEvent Guard::confirm(LiveEvent sample, uint32_t now) {
    if (sample != last_sample_) {
        since_ = now;
        repeats_ = 0;
        last_sample_ = sample;
    }
    repeats_ = std::min(3, repeats_ + 1);
    if (repeats_ < 3 || (sample == LiveEvent::SupplySag && now - since_ < 2000)) return LiveEvent::None;
    if (sample == LiveEvent::None) warning_ = false;
    if (should_lock(sample)) {
        if (warning_) return LiveEvent::None;
        warning_ = true;
    }
    return sample;
}

bool Guard::should_zeroize_cold(ColdStatus status) const {
    return !lab_mode_ && status != ColdStatus::ArmedOk && status != ColdStatus::WeakCell;
}

#ifdef ESP_PLATFORM
namespace {
adc_oneshot_unit_handle_t adc_unit = nullptr;
adc_cali_handle_t adc_cali_ch0 = nullptr;
adc_cali_handle_t adc_cali_ch1 = nullptr;
adc_cali_handle_t adc_cali_ch3 = nullptr;
temperature_sensor_handle_t temp_sensor = nullptr;

int to_mv(adc_cali_handle_t cali, int raw) {
    if (cali) {
        int mv = 0;
        if (adc_cali_raw_to_voltage(cali, raw, &mv) == ESP_OK) return mv;
    }
    // Fallback linear scaling at ADC_ATTEN_DB_12 on ESP32-C6 (0..3300 mV).
    return (raw * vdd_mv) / 4095;
}

void init_channel_cali(adc_channel_t chan, adc_cali_handle_t& out) {
    if (out) return;
#if ADC_CALI_SCHEME_CURVE_FITTING_SUPPORTED
    adc_cali_curve_fitting_config_t cfg = {};
    cfg.unit_id = ADC_UNIT_1;
    cfg.chan = chan;
    cfg.atten = ADC_ATTEN_DB_12;
    cfg.bitwidth = ADC_BITWIDTH_DEFAULT;
    if (adc_cali_create_scheme_curve_fitting(&cfg, &out) != ESP_OK) {
        out = nullptr;
    }
#else
    (void)chan;
#endif
}
} // namespace

bool Guard::hw_begin() {
    // The dev profile logs at debug level, and these would print 150 lines per second.
    esp_log_level_set("adc_hal", ESP_LOG_INFO);
    if (!adc_unit) {
        adc_oneshot_unit_init_cfg_t unit_cfg = {};
        unit_cfg.unit_id = ADC_UNIT_1;
        if (adc_oneshot_new_unit(&unit_cfg, &adc_unit) != ESP_OK) return false;
    }
    adc_oneshot_chan_cfg_t chan_cfg = {};
    chan_cfg.bitwidth = ADC_BITWIDTH_DEFAULT;
    chan_cfg.atten = ADC_ATTEN_DB_12;
    if (adc_oneshot_config_channel(adc_unit, ADC_CHANNEL_0, &chan_cfg) != ESP_OK) return false;
    if (adc_oneshot_config_channel(adc_unit, ADC_CHANNEL_1, &chan_cfg) != ESP_OK) return false;
    if (adc_oneshot_config_channel(adc_unit, ADC_CHANNEL_3, &chan_cfg) != ESP_OK) return false;

    // On a bench without the sensor the open input would drift through all voltages, and a drop to zero looks
    // like PANIC. The weak pull-up makes it read as "no sensor"; the bridge moves by 40 mV and is calibrated so.
    if (lab_mode_) gpio_set_pull_mode(static_cast<gpio_num_t>(RED_TAMPER_ADC_GPIO), GPIO_PULLUP_ONLY);

    init_channel_cali(ADC_CHANNEL_0, adc_cali_ch0);
    init_channel_cali(ADC_CHANNEL_1, adc_cali_ch1);
    init_channel_cali(ADC_CHANNEL_3, adc_cali_ch3);

    if (!temp_sensor) {
        temperature_sensor_config_t tcfg{};
        tcfg.range_min = -10;
        tcfg.range_max = 80;
        tcfg.clk_src = TEMPERATURE_SENSOR_CLK_SRC_DEFAULT;
        if (temperature_sensor_install(&tcfg, &temp_sensor) == ESP_OK) {
            temperature_sensor_enable(temp_sensor);
        }
    }
    return true;
}

bool Guard::hw_read_mv(int& io0_mv_out, int& io1_mv_out, float& die_temp_c_out) {
    if (!adc_unit) return false;
    int raw0 = 0, raw1 = 0;
    if (adc_oneshot_read(adc_unit, ADC_CHANNEL_0, &raw0) != ESP_OK) return false;
    if (adc_oneshot_read(adc_unit, ADC_CHANNEL_1, &raw1) != ESP_OK) return false;
    io0_mv_out = to_mv(adc_cali_ch0, raw0);
    io1_mv_out = to_mv(adc_cali_ch1, raw1);
    die_temp_c_out = 25.0f;
    if (temp_sensor) {
        temperature_sensor_get_celsius(temp_sensor, &die_temp_c_out);
    }
    return true;
}

bool Guard::hw_read_battery_pin_mv(int& pin_mv_out) {
    if (!adc_unit) return false;
    int sum = 0;
    constexpr int kSamples = 4;
    for (int i = 0; i < kSamples; ++i) {
        int raw = 0;
        if (adc_oneshot_read(adc_unit, ADC_CHANNEL_3, &raw) != ESP_OK) return false;
        sum += to_mv(adc_cali_ch3, raw);
    }
    pin_mv_out = sum / kSamples;
    return true;
}

bool Guard::hw_arm_cold_latch() {
    const gpio_num_t pin = static_cast<gpio_num_t>(RED_TAMPER_LATCH_GPIO);
    gpio_reset_pin(pin);
    gpio_set_direction(pin, GPIO_MODE_OUTPUT);
    gpio_set_level(pin, 1);
    esp_rom_delay_us(2500); // 2.5 ms pulse through 1N4148+1N5819 arms CD4013 [Q1=1, Q2=0]
    gpio_set_level(pin, 0);
    gpio_set_direction(pin, GPIO_MODE_INPUT);
    if (adc_unit) {
        adc_oneshot_chan_cfg_t chan_cfg = {};
        chan_cfg.bitwidth = ADC_BITWIDTH_DEFAULT;
        chan_cfg.atten = ADC_ATTEN_DB_12;
        adc_oneshot_config_channel(adc_unit, ADC_CHANNEL_1, &chan_cfg);
    }
    return true;
}
#endif

} // namespace tamper
