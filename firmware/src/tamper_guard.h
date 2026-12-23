#pragma once

#include <cstdint>

namespace tamper {

// Electrical constants matching RED CORE hardware design:
//   3.3V -> R_ref (2.2 kOhm 1%) -> IO0 (ADC1_CH0) -> [R_base (1.0 kOhm) + lid + 0.01mm wire] -> GND
//   PANIC button shorts IO0 directly to GND (< 120 mV).
//   CD4013BE dual flip-flop token [Q1=1, Q2=0] read via 1M / 2.2M / 1M DAC on IO1 (ADC1_CH1).
constexpr int vdd_mv = 3300;
constexpr float r_ref_ohm = 2200.0f;
constexpr float r_base_ohm = 1000.0f;
constexpr float copper_tcr_per_c = 0.00393f;
constexpr float bridge_tolerance_ratio = 0.07f; // +-7% window around temp-compensated V_nom
constexpr int bridge_min_tolerance_mv = 45;

constexpr int panic_threshold_mv = 120;
constexpr int open_threshold_mv = 3050;
constexpr int latch_nominal_mv = 1220; // what the limits of evaluate_cold_latch_mv() are made for

enum class ColdStatus : uint8_t {
    ArmedOk = 0,            // [Q1=1, Q2=0] (~1220 mV): cocoon intact, CR2032 untouched
    ColdWireCut = 1,        // [Q1=1, Q2=1] (>= 1520 mV): 0.01mm wire broke while unpowered
    ColdBatteryRemoved = 2, // [Q1=0, Q2=0] (< 300 mV): CR2032 pulled or shorted
    ColdLatchFault = 3,     // indeterminate low band
    WeakCell = 4,
    HighLatchFault = 5
};

enum class LiveEvent : uint8_t {
    None = 0,
    PanicButton = 1,         // Red PANIC button under 3D flip-cover pressed (< 120 mV)
    LiveWireOpen = 2,        // 0.01mm wire broken or lid contact opened (> 3050 mV)
    LiveBridgeOrThermal = 3,
    SupplySag = 4,
    WeakCell = 5
};

struct Supply {
    bool present = false;
    int vbat_mv = 0;
};

struct Calibration {
    bool valid = false;
    int v_nom_mv = 1031;       // Baseline IO0 voltage at calibration
    float t_cal_c = 25.0f;     // ESP32-C6 internal die temperature at calibration
    float r_wire_ohm = 0.0f;   // Inferred 0.01mm copper mesh resistance at t_cal_c
};

const char* cold_status_name(ColdStatus status);
const char* live_event_name(LiveEvent ev);

// Classifies IO1 (ADC1_CH1) millivolts from the CR2032-backed CD4013BE differential latch.
ColdStatus evaluate_cold_latch_mv(int io1_mv);

class Guard {
public:
    explicit Guard(bool lab_mode = true);

    void set_lab_mode(bool lab_mode) { lab_mode_ = lab_mode; }
    bool lab_mode() const { return lab_mode_; }

    // Calibrates individual 0.01mm winding resistance fingerprint (supports 5 Ohm .. 20 kOhm).
    bool calibrate(int io0_mv, float die_temp_c);
    void load_calibration(const Calibration& cal) { cal_ = cal; }
    const Calibration& calibration() const { return cal_; }

    // Computes expected IO0 millivolts at current ESP32-C6 die temperature using copper TCR.
    int expected_mv(float die_temp_c) const;

    // Evaluates live IO0 reading against calibrated window, open-circuit, and PANIC button.
    LiveEvent evaluate_live(int io0_mv, float die_temp_c, Supply battery = {}) const;

    LiveEvent sample(int io0_mv, int io1_mv, float die_temp_c, Supply battery = {}) const;
    // The real voltage of an armed latch depends on the resistors around it. Learned right after arming,
    // it scales all limits; until then they are those of the calculated circuit.
    bool learn_latch(int armed_mv);
    int latch_learned_mv() const { return latch_known_ ? latch_mv_ : 0; }
    // The coin cell is empty or was taken out. Never true for a board that has not shown a working latch.
    bool latch_lost(int io1_mv) const { return latch_known_ && evaluate_boot_cold(io1_mv) == ColdStatus::ColdBatteryRemoved; }
    // Evaluates boot-time cold-tamper latch reading on IO1.
    ColdStatus evaluate_boot_cold(int io1_mv) const { return evaluate_cold_latch_mv(scaled_latch_mv(io1_mv)); }

    // Require three samples, or two continuous seconds for a supply sag.
    LiveEvent confirm(LiveEvent sample, uint32_t now = 0);
    bool power_warning() const { return warning_; }

    // True when a tamper event must erase the keys. In lab mode only the PANIC button does, and only
    // if the sensor loop was found at boot: an unconnected pin also reads as a pressed button.
    bool should_lock(LiveEvent ev) const {
        return !lab_mode_ && (ev == LiveEvent::SupplySag || ev == LiveEvent::WeakCell);
    }
    bool should_zeroize(LiveEvent ev) const;
    bool should_zeroize_cold(ColdStatus status) const;

#ifdef ESP_PLATFORM
    // Initializes ESP32-C6 shared ADC1 (IO0 tamper, IO1 cold latch, IO3 battery divider)
    // and internal die temperature sensor, plus eFuse curve-fitting ADC calibration.
    bool hw_begin();
    bool hw_read_mv(int& io0_mv_out, int& io1_mv_out, float& die_temp_c_out);
    // Reads 4-sample averaged calibrated pin voltage on IO3 (ADC1_CH3, 1:2 battery divider).
    bool hw_read_battery_pin_mv(int& pin_mv_out);
    // Drives IO1 HIGH for 2 ms via 1N4148+1N5819 to arm CD4013BE differential token [1,0].
    bool hw_arm_cold_latch();
#endif

private:
    int scaled_latch_mv(int io1_mv) const { return io1_mv * latch_nominal_mv / latch_mv_; }

    int latch_mv_ = latch_nominal_mv;
    bool latch_known_ = false;
    bool lab_mode_ = true;
    LiveEvent last_sample_ = LiveEvent::None;
    int repeats_ = 0;
    uint32_t since_ = 0;
    bool warning_ = false;
    Calibration cal_{};
};

} // namespace tamper
