#include "radio.h"

#include <string.h>

#include "main.h"
#include "sx126x.h"
#include "sx126x_hal.h"

// The EBYTE HAL (e22_hal.c) ignores the driver context; any non-null pointer will do.
static const uint8_t context_tag;
#define CTX ((const void*)&context_tag)

#define RX_QUEUE_DEPTH 4

typedef struct {
    uint8_t data[255];
    uint8_t length;
    int8_t rssi;
    int8_t snr;
} radio_rx_slot_t;

static sx126x_pkt_params_lora_t packet = {
    .preamble_len_in_symb = 8,
    .header_type = SX126X_LORA_PKT_EXPLICIT,
    .pld_len_in_bytes = 255,
    .crc_is_on = true,
    .invert_iq_is_on = false,
};

static volatile bool tx_busy;
static uint32_t tx_started;
static volatile bool rx_seen;
static uint32_t rx_seen_at;
static uint8_t current_sf = RADIO_SF_NEAR;
static radio_rx_slot_t rx_queue[RX_QUEUE_DEPTH];
static volatile uint8_t rx_head;
static volatile uint8_t rx_tail;
static volatile uint8_t rx_count;
static volatile uint32_t rx_dropped;
static volatile uint8_t rx_spoiled;
static uint32_t current_freq_hz = RADIO_FREQ_HZ;
static int8_t current_power_dbm = RADIO_POWER_DBM;
static int8_t last_power_dbm = RADIO_POWER_DBM;

// Caller keeps the DIO1 interrupt from running in between (it uses the same SPI bus).
static void start_receive(void) {
    rx_seen = false;
    packet.pld_len_in_bytes = 255;
    sx126x_set_lora_pkt_params(CTX, &packet);
    const sx126x_irq_mask_t irqs = SX126X_IRQ_RX_DONE | SX126X_IRQ_CRC_ERROR | SX126X_IRQ_HEADER_ERROR;
    // The preamble and header flags are only polled by radio_receiving(); they raise no interrupt.
    sx126x_set_dio_irq_params(CTX, irqs | SX126X_IRQ_PREAMBLE_DETECTED | SX126X_IRQ_HEADER_VALID, irqs,
                              SX126X_IRQ_NONE, SX126X_IRQ_NONE);
    sx126x_clear_irq_status(CTX, SX126X_IRQ_ALL);
    sx126x_rf_switch_rx();
    sx126x_set_rx(CTX, 0);  // single receive without timeout; re-armed after every packet
}

static void apply_modulation(void) {
    const sx126x_mod_params_lora_t modulation = {.sf = (sx126x_lora_sf_t)current_sf, .bw = SX126X_LORA_BW_125,
                                                 .cr = SX126X_LORA_CR_4_5, .ldro = false};
    sx126x_set_lora_mod_params(CTX, &modulation);
}

bool radio_init(void) {
    HAL_NVIC_DisableIRQ(EXTI3_IRQn);  // also called to recover while the chip may still signal
    tx_busy = false;
    rx_seen = false;
    rx_head = 0;
    rx_tail = 0;
    rx_count = 0;
    rx_dropped = 0;

    sx126x_reset(CTX);
    sx126x_wakeup(CTX);
    sx126x_set_standby(CTX, SX126X_STANDBY_CFG_RC);

    // A scratch register round trip proves the SPI wiring before anything else.
    uint8_t probe = 0xA5;
    sx126x_write_register(CTX, 0x06BB, &probe, 1);
    probe = 0;
    sx126x_read_register(CTX, 0x06BB, &probe, 1);
    if (probe != 0xA5) return false;

    sx126x_set_reg_mode(CTX, SX126X_REG_MODE_DCDC);
    sx126x_set_dio2_as_rf_sw_ctrl(CTX, false);  // the board drives TXEN/RXEN from the STM32
    sx126x_set_dio3_as_tcxo_ctrl(CTX, SX126X_TCXO_CTRL_3_3V, 320);
    sx126x_cal(CTX, SX126X_CAL_ALL);

    sx126x_errors_mask_t errors = 0;
    sx126x_clear_device_errors(CTX);
    sx126x_set_standby(CTX, SX126X_STANDBY_CFG_XOSC);
    sx126x_get_device_errors(CTX, &errors);
    if (errors & SX126X_ERRORS_XOSC_START) return false;

    sx126x_set_pkt_type(CTX, SX126X_PKT_TYPE_LORA);
    sx126x_set_rf_freq(CTX, current_freq_hz);
    sx126x_cal_img_in_mhz(CTX, 430, 440);

    const sx126x_pa_cfg_params_t pa = {.pa_duty_cycle = 0x04, .hp_max = 0x07, .device_sel = 0x00, .pa_lut = 0x01};
    sx126x_set_pa_cfg(CTX, &pa);
    sx126x_cfg_tx_clamp(CTX);  // the data sheet: otherwise a poor antenna costs 5 dB
    sx126x_set_tx_params(CTX, current_power_dbm, SX126X_RAMP_40_US);
    sx126x_set_rx_tx_fallback_mode(CTX, SX126X_FALLBACK_STDBY_RC);
    sx126x_cfg_rx_boosted(CTX, true);  // better sensitivity for about 0.5 mA more

    apply_modulation();
    sx126x_set_lora_sync_word(CTX, 0x12);

    start_receive();
    HAL_NVIC_EnableIRQ(EXTI3_IRQn);
    return true;
}

bool radio_busy(void) {
    // The longest packet takes 0.4 s at SF7 and 1.3 s at SF9.
    if (tx_busy && HAL_GetTick() - tx_started > 3000U) {
        gpio_led_tx_off();
        radio_init();
    }
    return tx_busy;
}

bool radio_receiving(void) {
    sx126x_irq_mask_t irq = SX126X_IRQ_NONE;
    HAL_NVIC_DisableIRQ(EXTI3_IRQn);
    if (!tx_busy) sx126x_get_irq_status(CTX, &irq);
    HAL_NVIC_EnableIRQ(EXTI3_IRQn);
    irq &= SX126X_IRQ_PREAMBLE_DETECTED | SX126X_IRQ_HEADER_VALID;
    if (irq == SX126X_IRQ_NONE) {
        rx_seen = false;
        return false;
    }
    const uint32_t now = HAL_GetTick();
    if (!rx_seen) {
        rx_seen = true;
        rx_seen_at = now;
    }
    // Noise can look like a preamble; without a header it must not block sending for long.
    const uint32_t limit = radio_rx_limit_ms(current_sf, (irq & SX126X_IRQ_HEADER_VALID) != 0);
    if (now - rx_seen_at < limit) return true;
    HAL_NVIC_DisableIRQ(EXTI3_IRQn);
    sx126x_clear_irq_status(CTX, irq);
    HAL_NVIC_EnableIRQ(EXTI3_IRQn);
    rx_seen = false;
    return false;
}

bool radio_reconfigure(uint32_t freq_hz, int8_t power_dbm, uint8_t sf) {
    if (tx_busy) return false;
    if (freq_hz < RADIO_FREQ_MIN_HZ || freq_hz > RADIO_FREQ_MAX_HZ) return false;
    if (power_dbm < RADIO_POWER_MIN_DBM || power_dbm > RADIO_POWER_MAX_DBM) return false;
    if (sf != RADIO_SF_NEAR && sf != RADIO_SF_FAR) return false;
    HAL_NVIC_DisableIRQ(EXTI3_IRQn);
    sx126x_set_standby(CTX, SX126X_STANDBY_CFG_RC);
    sx126x_set_rf_freq(CTX, freq_hz);
    sx126x_set_tx_params(CTX, power_dbm, SX126X_RAMP_40_US);
    current_freq_hz = freq_hz;
    current_power_dbm = last_power_dbm = power_dbm;
    current_sf = sf;
    apply_modulation();
    start_receive();
    HAL_NVIC_EnableIRQ(EXTI3_IRQn);
    return true;
}

uint32_t radio_air_bps(void) {
    return current_sf == RADIO_SF_FAR ? 1758UL : 5470UL;
}

uint8_t radio_current_sf(void) {
    return current_sf;
}

uint32_t radio_current_freq_hz(void) {
    return current_freq_hz;
}

int8_t radio_current_power_dbm(void) {
    return current_power_dbm;
}

uint32_t radio_rx_drops(void) {
    return rx_dropped;
}

uint8_t radio_take_spoiled(void) {
    const uint8_t length = rx_spoiled;
    if (length) rx_spoiled = 0;
    return length;
}

int8_t radio_last_power_dbm(void) {
    return last_power_dbm;
}

bool radio_transmit(const uint8_t* data, uint8_t length, uint8_t quiet) {
    if (tx_busy || length == 0) return false;
    const int16_t power = (int16_t)(current_power_dbm - quiet);
    HAL_NVIC_DisableIRQ(EXTI3_IRQn);
    sx126x_set_standby(CTX, SX126X_STANDBY_CFG_RC);
    last_power_dbm = (int8_t)(power < RADIO_POWER_MIN_DBM ? RADIO_POWER_MIN_DBM : power);
    sx126x_set_tx_params(CTX, last_power_dbm, SX126X_RAMP_40_US);
    packet.pld_len_in_bytes = length;
    sx126x_set_lora_pkt_params(CTX, &packet);
    sx126x_write_buffer(CTX, 0x00, data, length);
    sx126x_set_dio_irq_params(CTX, SX126X_IRQ_TX_DONE, SX126X_IRQ_TX_DONE, SX126X_IRQ_NONE, SX126X_IRQ_NONE);
    sx126x_clear_irq_status(CTX, SX126X_IRQ_ALL);
    sx126x_rf_switch_tx();
    tx_busy = true;
    tx_started = HAL_GetTick();
    gpio_led_tx_on();
    sx126x_set_tx(CTX, 0);
    HAL_NVIC_EnableIRQ(EXTI3_IRQn);
    return true;
}

bool radio_take(uint8_t* data, uint8_t* length, int8_t* rssi, int8_t* snr) {
    bool took = false;
    HAL_NVIC_DisableIRQ(EXTI3_IRQn);
    if (rx_count > 0) {
        const radio_rx_slot_t* slot = &rx_queue[rx_tail];
        memcpy(data, slot->data, slot->length);
        *length = slot->length;
        *rssi = slot->rssi;
        *snr = slot->snr;
        rx_tail = (uint8_t)((rx_tail + 1U) % RX_QUEUE_DEPTH);
        rx_count--;
        took = true;
    }
    HAL_NVIC_EnableIRQ(EXTI3_IRQn);
    return took;
}

// DIO1 interrupt; the name is the one EBYTE's gpio.c calls from HAL_GPIO_EXTI_Callback.
void e22_demo_dio1_interrupt_callback(void) {
    sx126x_irq_mask_t irq = SX126X_IRQ_NONE;
    sx126x_get_irq_status(CTX, &irq);
    if (irq == SX126X_IRQ_NONE) return;
    sx126x_clear_irq_status(CTX, irq);

    if (irq & SX126X_IRQ_TX_DONE) {
        tx_busy = false;
        gpio_led_tx_off();
        start_receive();
    }
    if (irq & (SX126X_IRQ_RX_DONE | SX126X_IRQ_CRC_ERROR | SX126X_IRQ_HEADER_ERROR)) {
        if ((irq & SX126X_IRQ_RX_DONE) && !(irq & SX126X_IRQ_CRC_ERROR)) {
            sx126x_rx_buffer_status_t buffer;
            sx126x_pkt_status_lora_t status;
            sx126x_get_rx_buffer_status(CTX, &buffer);
            sx126x_get_lora_pkt_status(CTX, &status);
            if (buffer.pld_len_in_bytes != 0) {
                if (rx_count < RX_QUEUE_DEPTH) {
                    radio_rx_slot_t* slot = &rx_queue[rx_head];
                    sx126x_read_buffer(CTX, buffer.buffer_start_pointer, slot->data, buffer.pld_len_in_bytes);
                    slot->length = buffer.pld_len_in_bytes;
                    slot->rssi = status.rssi_pkt_in_dbm;
                    slot->snr = status.snr_pkt_in_db;
                    rx_head = (uint8_t)((rx_head + 1U) % RX_QUEUE_DEPTH);
                    rx_count++;
                    gpio_led_rx_on();
                } else {
                    rx_dropped++;
                }
            }
        }
        if (irq & SX126X_IRQ_CRC_ERROR) {
            sx126x_rx_buffer_status_t buffer;
            sx126x_get_rx_buffer_status(CTX, &buffer);
            rx_spoiled = buffer.pld_len_in_bytes;
        }
        start_receive();
    }
}
