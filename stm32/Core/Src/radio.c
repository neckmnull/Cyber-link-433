#include "radio.h"

#include <string.h>

#include "main.h"
#include "sx126x.h"
#include "sx126x_hal.h"

// The EBYTE HAL (e22_hal.c) ignores the driver context; any non-null pointer will do.
static const uint8_t context_tag;
#define CTX ((const void*)&context_tag)

static sx126x_pkt_params_lora_t packet = {
    .preamble_len_in_symb = 8,
    .header_type = SX126X_LORA_PKT_EXPLICIT,
    .pld_len_in_bytes = 255,
    .crc_is_on = true,
    .invert_iq_is_on = false,
};

static volatile bool tx_busy;
static volatile bool rx_ready;
static uint8_t rx_buffer[255];
static volatile uint8_t rx_length;
static volatile int8_t rx_rssi;
static volatile int8_t rx_snr;

// Caller keeps the DIO1 interrupt from running in between (it uses the same SPI bus).
static void start_receive(void) {
    packet.pld_len_in_bytes = 255;
    sx126x_set_lora_pkt_params(CTX, &packet);
    const sx126x_irq_mask_t irqs = SX126X_IRQ_RX_DONE | SX126X_IRQ_CRC_ERROR | SX126X_IRQ_HEADER_ERROR;
    sx126x_set_dio_irq_params(CTX, irqs, irqs, SX126X_IRQ_NONE, SX126X_IRQ_NONE);
    sx126x_clear_irq_status(CTX, SX126X_IRQ_ALL);
    sx126x_rf_switch_rx();
    sx126x_set_rx(CTX, 0);  // single receive without timeout; re-armed after every packet
}

bool radio_init(void) {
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
    sx126x_set_rf_freq(CTX, RADIO_FREQ_HZ);
    sx126x_cal_img_in_mhz(CTX, 430, 440);

    const sx126x_pa_cfg_params_t pa = {.pa_duty_cycle = 0x04, .hp_max = 0x07, .device_sel = 0x00, .pa_lut = 0x01};
    sx126x_set_pa_cfg(CTX, &pa);
    sx126x_set_tx_params(CTX, RADIO_POWER_DBM, SX126X_RAMP_40_US);
    sx126x_set_rx_tx_fallback_mode(CTX, SX126X_FALLBACK_STDBY_RC);
    sx126x_cfg_rx_boosted(CTX, false);

    const sx126x_mod_params_lora_t modulation = {
        .sf = SX126X_LORA_SF7, .bw = SX126X_LORA_BW_125, .cr = SX126X_LORA_CR_4_5, .ldro = false};
    sx126x_set_lora_mod_params(CTX, &modulation);
    sx126x_set_lora_sync_word(CTX, 0x12);

    start_receive();
    return true;
}

bool radio_busy(void) {
    return tx_busy;
}

bool radio_transmit(const uint8_t* data, uint8_t length) {
    if (tx_busy || length == 0) return false;
    HAL_NVIC_DisableIRQ(EXTI3_IRQn);
    sx126x_set_standby(CTX, SX126X_STANDBY_CFG_RC);
    packet.pld_len_in_bytes = length;
    sx126x_set_lora_pkt_params(CTX, &packet);
    sx126x_write_buffer(CTX, 0x00, data, length);
    sx126x_set_dio_irq_params(CTX, SX126X_IRQ_TX_DONE, SX126X_IRQ_TX_DONE, SX126X_IRQ_NONE, SX126X_IRQ_NONE);
    sx126x_clear_irq_status(CTX, SX126X_IRQ_ALL);
    sx126x_rf_switch_tx();
    tx_busy = true;
    gpio_led_tx_on();
    sx126x_set_tx(CTX, 0);
    HAL_NVIC_EnableIRQ(EXTI3_IRQn);
    return true;
}

bool radio_take(uint8_t* data, uint8_t* length, int8_t* rssi, int8_t* snr) {
    if (!rx_ready) return false;
    HAL_NVIC_DisableIRQ(EXTI3_IRQn);
    memcpy(data, rx_buffer, rx_length);
    *length = rx_length;
    *rssi = rx_rssi;
    *snr = rx_snr;
    rx_ready = false;
    HAL_NVIC_EnableIRQ(EXTI3_IRQn);
    return true;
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
        // A packet the main loop has not taken yet is kept; the newer one is dropped.
        if ((irq & SX126X_IRQ_RX_DONE) && !(irq & SX126X_IRQ_CRC_ERROR) && !rx_ready) {
            sx126x_rx_buffer_status_t buffer;
            sx126x_pkt_status_lora_t status;
            sx126x_get_rx_buffer_status(CTX, &buffer);
            sx126x_get_lora_pkt_status(CTX, &status);
            if (buffer.pld_len_in_bytes != 0) {
                sx126x_read_buffer(CTX, buffer.buffer_start_pointer, rx_buffer, buffer.pld_len_in_bytes);
                rx_length = buffer.pld_len_in_bytes;
                rx_rssi = status.rssi_pkt_in_dbm;
                rx_snr = status.snr_pkt_in_db;
                rx_ready = true;
                gpio_led_rx_on();
            }
        }
        start_receive();
    }
}
