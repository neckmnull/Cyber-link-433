/* The part of STM32 HAL, u8g2 and the SX126x driver that the radio pod firmware uses. */
#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

enum { SIM_STANDBY = 0, SIM_RX = 1, SIM_TX = 2 };

/* Shared with the test program, which plays the SX1268 chip and the air. */
typedef struct {
    void* self;
    uint32_t (*tick_ms)(void* self);
    void (*idle)(void* self); /* the main loop passes the time, interrupts may arrive */
    void (*uart_tx)(void* self, const uint8_t* data, uint16_t size); /* blocking, as in HAL */
    void (*mode)(void* self, int mode);
    uint32_t freq_hz;
    int8_t power_dbm;
    uint8_t sf, scratch;
    uint16_t irq, irq_mask;
    uint8_t buffer[256];
    uint8_t length;
    int8_t rssi, snr;
    uint32_t entropy;
    uint32_t unique; /* number of the chip */
    bool broken; /* the chip does not answer over SPI */
    uint16_t tone; /* buzzer of the EBYTE board, Hz */
    unsigned beeps;
} sim_pod_t;

#ifdef SIM_POD_IMAGE
extern sim_pod_t* sim;
#define UNUSED __attribute__((unused))
#define STUB static inline UNUSED

/* ---------------------------------------------------------------- HAL */
typedef struct { volatile uint32_t SR, DR; } USART_TypeDef;
typedef struct { volatile uint32_t KR, PR, RLR, SR; } IWDG_TypeDef;
typedef struct { volatile uint32_t VAL; } SysTick_Type;
typedef struct { int unused; } GPIO_TypeDef;
typedef struct { uint32_t Pin, Mode, Pull, Speed; } GPIO_InitTypeDef;
typedef struct {
    USART_TypeDef* Instance;
    struct { uint32_t BaudRate, WordLength, StopBits, Parity, Mode, HwFlowCtl, OverSampling; } Init;
} UART_HandleTypeDef;
typedef struct {
    uint32_t OscillatorType, HSEState, HSEPredivValue, HSIState;
    struct { uint32_t PLLState, PLLSource, PLLMUL; } PLL;
} RCC_OscInitTypeDef;
typedef struct { uint32_t ClockType, SYSCLKSource, AHBCLKDivider, APB1CLKDivider, APB2CLKDivider; } RCC_ClkInitTypeDef;
typedef struct { uint32_t PeriphClockSelection, UsbClockSelection; } RCC_PeriphCLKInitTypeDef;
typedef struct { int unused; } I2C_HandleTypeDef;
extern USART_TypeDef sim_usart1;
extern IWDG_TypeDef sim_iwdg;
extern SysTick_Type sim_systick;
extern GPIO_TypeDef sim_gpioa;
extern I2C_HandleTypeDef hi2c2;
#define USART1 (&sim_usart1)
#define IWDG (&sim_iwdg)
#define SysTick (&sim_systick)
#define GPIOA (&sim_gpioa)
#define USART_SR_RXNE 0x20U
enum {
    HAL_OK = 0, HAL_ERROR = 1, GPIO_PIN_9, GPIO_PIN_10, GPIO_MODE_AF_PP, GPIO_MODE_INPUT, GPIO_SPEED_FREQ_HIGH,
    GPIO_PULLUP, UART_WORDLENGTH_8B, UART_STOPBITS_1, UART_PARITY_NONE, UART_MODE_TX_RX, UART_HWCONTROL_NONE,
    UART_OVERSAMPLING_16, UART_IT_RXNE, USART1_IRQn, EXTI3_IRQn, RCC_OSCILLATORTYPE_HSE, RCC_HSE_ON,
    RCC_HSE_PREDIV_DIV1, RCC_HSI_ON, RCC_PLL_ON, RCC_PLLSOURCE_HSE, RCC_PLL_MUL9, RCC_CLOCKTYPE_HCLK = 0x100,
    RCC_CLOCKTYPE_SYSCLK = 0x200, RCC_CLOCKTYPE_PCLK1 = 0x400, RCC_CLOCKTYPE_PCLK2 = 0x800, RCC_SYSCLKSOURCE_PLLCLK,
    RCC_SYSCLK_DIV1, RCC_HCLK_DIV2, RCC_HCLK_DIV1, FLASH_LATENCY_2, RCC_PERIPHCLK_USB, RCC_USBCLKSOURCE_PLL_DIV1_5
};
#define __HAL_RCC_USART1_CLK_ENABLE() ((void)0)
#define __HAL_RCC_GPIOA_CLK_ENABLE() ((void)0)
#define __HAL_UART_ENABLE_IT(h, it) ((void)0)
#define __disable_irq() ((void)0)
extern unsigned sim_spins;
/* Called at least once per turn of the main loop: here time passes and interrupts arrive. */
STUB void HAL_NVIC_DisableIRQ(int irq UNUSED) {
    sim_spins = 0;
    sim_systick.VAL = sim->entropy;
    sim->idle(sim->self);
}
STUB uint32_t HAL_GetTick(void) {
    if (++sim_spins > 20) HAL_NVIC_DisableIRQ(0); /* without the radio chip the loop only asks for the time */
    return sim->tick_ms(sim->self);
}
STUB void HAL_NVIC_EnableIRQ(int irq UNUSED) {}
STUB void HAL_NVIC_SetPriority(int irq UNUSED, int a UNUSED, int b UNUSED) {}
STUB uint32_t HAL_GetUIDw0(void) { return sim->unique; }
STUB uint32_t HAL_GetUIDw1(void) { return 0x1234U; }
STUB uint32_t HAL_GetUIDw2(void) { return 0x5678U; }
STUB void HAL_Init(void) {}
STUB void HAL_Delay(uint32_t ms UNUSED) {}
STUB void HAL_GPIO_Init(GPIO_TypeDef* p UNUSED, GPIO_InitTypeDef* i UNUSED) {}
STUB int HAL_UART_Init(UART_HandleTypeDef* h UNUSED) { return HAL_OK; }
STUB int HAL_UART_Transmit(UART_HandleTypeDef* h UNUSED, const uint8_t* d, uint16_t n, uint32_t t UNUSED) {
    sim->uart_tx(sim->self, d, n);
    return HAL_OK;
}
STUB int HAL_RCC_OscConfig(RCC_OscInitTypeDef* c UNUSED) { return HAL_OK; }
STUB int HAL_RCC_ClockConfig(RCC_ClkInitTypeDef* c UNUSED, uint32_t l UNUSED) { return HAL_OK; }
STUB int HAL_RCCEx_PeriphCLKConfig(RCC_PeriphCLKInitTypeDef* c UNUSED) { return HAL_OK; }
/* No OLED is connected: the pod must work without it. */
STUB int HAL_I2C_IsDeviceReady(I2C_HandleTypeDef* h UNUSED, uint16_t a UNUSED, uint32_t n UNUSED, uint32_t t UNUSED) {
    return HAL_ERROR;
}
STUB int HAL_I2C_Master_Transmit(I2C_HandleTypeDef* h UNUSED, uint16_t a UNUSED, uint8_t* d UNUSED, uint16_t n UNUSED,
                                 uint32_t t UNUSED) {
    return HAL_ERROR;
}
void Error_Handler(void);
STUB void MX_GPIO_Init(void) {}
STUB void MX_SPI1_Init(void) {}
STUB void MX_I2C2_Init(void) {}
STUB void MX_USB_DEVICE_Init(void) {}
STUB void usb_printf(const char* f UNUSED, ...) {}
#define SysTick_IRQn (-1)
#define USBD_STATE_CONFIGURED 3
typedef struct { int dev_state; void* pClassData; } USBD_HandleTypeDef;
typedef struct { uint32_t period; } TIM_HandleTypeDef;
extern TIM_HandleTypeDef htim2;
#define TIM_CHANNEL_2 4
#define __HAL_TIM_SET_AUTORELOAD(h, n) ((h)->period = (n))
#define __HAL_TIM_SET_COMPARE(h, c, n) ((void)(n))
STUB void MX_TIM2_Init(void) {}
STUB void buzzer_on(void) {
    if (!sim->tone) sim->beeps++;
    sim->tone = (uint16_t)(1000000U / (htim2.period + 1U));
}
STUB void buzzer_off(void) { sim->tone = 0; }
STUB void gpio_led_rx_on(void) {}
STUB void gpio_led_rx_off(void) {}
STUB void gpio_led_tx_on(void) {}
STUB void gpio_led_tx_off(void) {}

/* ---------------------------------------------------------------- u8g2 */
typedef struct { int unused; } u8g2_t;
typedef struct { int unused; } u8x8_t;
enum { U8X8_MSG_BYTE_START_TRANSFER, U8X8_MSG_BYTE_SEND, U8X8_MSG_BYTE_END_TRANSFER, U8X8_MSG_DELAY_MILLI, U8G2_R1, U8G2_DRAW_ALL };
typedef uint8_t (*sim_u8x8_cb)(u8x8_t*, uint8_t, uint8_t, void*);
STUB void u8g2_Setup_ssd1306_i2c_128x64_noname_f(u8g2_t* s UNUSED, int r UNUSED, sim_u8x8_cb a UNUSED,
                                                 sim_u8x8_cb b UNUSED) {}
STUB void u8g2_InitDisplay(u8g2_t* s UNUSED) {}
STUB void u8g2_SetPowerSave(u8g2_t* s UNUSED, int on UNUSED) {}
STUB void u8g2_ClearBuffer(u8g2_t* s UNUSED) {}
STUB void u8g2_SendBuffer(u8g2_t* s UNUSED) {}
STUB void u8g2_SetDrawColor(u8g2_t* s UNUSED, uint8_t c UNUSED) {}
STUB void u8g2_DrawBox(u8g2_t* s UNUSED, int x UNUSED, int y UNUSED, int w UNUSED, int h UNUSED) {}
STUB void u8g2_DrawRFrame(u8g2_t* s UNUSED, int x UNUSED, int y UNUSED, int w UNUSED, int h UNUSED, int r UNUSED) {}
STUB void u8g2_DrawRBox(u8g2_t* s UNUSED, int x UNUSED, int y UNUSED, int w UNUSED, int h UNUSED, int r UNUSED) {}
STUB void u8g2_DrawXBM(u8g2_t* s UNUSED, int x UNUSED, int y UNUSED, int w UNUSED, int h UNUSED, const uint8_t* b UNUSED) {}
STUB void u8g2_SetBitmapMode(u8g2_t* s UNUSED, uint8_t m UNUSED) {}
STUB void u8g2_DrawDisc(u8g2_t* s UNUSED, int x UNUSED, int y UNUSED, int r UNUSED, int o UNUSED) {}

/* ---------------------------------------------------------------- SX126x driver */
typedef uint16_t sx126x_irq_mask_t;
typedef uint16_t sx126x_errors_mask_t;
typedef int sx126x_lora_sf_t;
enum {
    SX126X_LORA_PKT_EXPLICIT, SX126X_LORA_BW_125, SX126X_LORA_CR_4_5, SX126X_STANDBY_CFG_RC, SX126X_STANDBY_CFG_XOSC,
    SX126X_REG_MODE_DCDC, SX126X_TCXO_CTRL_3_3V, SX126X_CAL_ALL, SX126X_PKT_TYPE_LORA, SX126X_RAMP_40_US,
    SX126X_FALLBACK_STDBY_RC, SX126X_ERRORS_XOSC_START = 0x20
};
typedef struct {
    uint16_t preamble_len_in_symb;
    int header_type;
    uint8_t pld_len_in_bytes;
    bool crc_is_on, invert_iq_is_on;
} sx126x_pkt_params_lora_t;
typedef struct { sx126x_lora_sf_t sf; int bw, cr; bool ldro; } sx126x_mod_params_lora_t;
typedef struct { uint8_t pa_duty_cycle, hp_max, device_sel, pa_lut; } sx126x_pa_cfg_params_t;
typedef struct { uint8_t pld_len_in_bytes, buffer_start_pointer; } sx126x_rx_buffer_status_t;
typedef struct { int8_t rssi_pkt_in_dbm, snr_pkt_in_db; } sx126x_pkt_status_lora_t;
STUB void sx126x_wakeup(const void* c UNUSED) {}
STUB void sx126x_set_reg_mode(const void* c UNUSED, int a UNUSED) {}
STUB void sx126x_set_dio2_as_rf_sw_ctrl(const void* c UNUSED, bool a UNUSED) {}
STUB void sx126x_set_dio3_as_tcxo_ctrl(const void* c UNUSED, int a UNUSED, uint32_t b UNUSED) {}
STUB void sx126x_cal(const void* c UNUSED, int a UNUSED) {}
STUB void sx126x_clear_device_errors(const void* c UNUSED) {}
STUB void sx126x_set_pkt_type(const void* c UNUSED, int a UNUSED) {}
STUB void sx126x_cal_img_in_mhz(const void* c UNUSED, uint16_t a UNUSED, uint16_t b UNUSED) {}
STUB void sx126x_set_pa_cfg(const void* c UNUSED, const sx126x_pa_cfg_params_t* a UNUSED) {}
STUB void sx126x_set_rx_tx_fallback_mode(const void* c UNUSED, int a UNUSED) {}
STUB void sx126x_cfg_tx_clamp(const void* c UNUSED) {}
STUB void sx126x_cfg_rx_boosted(const void* c UNUSED, bool a UNUSED) {}
STUB void sx126x_set_lora_sync_word(const void* c UNUSED, uint8_t a UNUSED) {}
STUB void sx126x_rf_switch_rx(void) {}
STUB void sx126x_rf_switch_tx(void) {}
STUB void sx126x_reset(const void* c UNUSED) {
    sim->mode(sim->self, SIM_STANDBY);
    sim->irq = 0;
}
STUB void sx126x_set_standby(const void* c UNUSED, int a UNUSED) { sim->mode(sim->self, SIM_STANDBY); }
STUB void sx126x_write_register(const void* c UNUSED, uint16_t r UNUSED, const uint8_t* d, uint8_t n UNUSED) {
    sim->scratch = *d;
}
STUB void sx126x_read_register(const void* c UNUSED, uint16_t r UNUSED, uint8_t* d, uint8_t n UNUSED) {
    *d = sim->broken ? 0 : sim->scratch;
}
STUB void sx126x_get_device_errors(const void* c UNUSED, sx126x_errors_mask_t* e) { *e = 0; }
STUB void sx126x_set_rf_freq(const void* c UNUSED, uint32_t hz) { sim->freq_hz = hz; }
STUB void sx126x_set_tx_params(const void* c UNUSED, int8_t p, int r UNUSED) { sim->power_dbm = p; }
STUB void sx126x_set_lora_mod_params(const void* c UNUSED, const sx126x_mod_params_lora_t* m) {
    sim->sf = (uint8_t)m->sf;
}
STUB void sx126x_set_lora_pkt_params(const void* c UNUSED, const sx126x_pkt_params_lora_t* p) {
    sim->length = p->pld_len_in_bytes;
}
STUB void sx126x_set_dio_irq_params(const void* c UNUSED, uint16_t irq UNUSED, uint16_t dio1, uint16_t d2 UNUSED,
                                    uint16_t d3 UNUSED) {
    sim->irq_mask = dio1;
}
STUB void sx126x_clear_irq_status(const void* c UNUSED, uint16_t m) { sim->irq = (uint16_t)(sim->irq & ~m); }
STUB void sx126x_get_irq_status(const void* c UNUSED, sx126x_irq_mask_t* m) { *m = sim->irq; }
STUB void sx126x_set_rx(const void* c UNUSED, uint32_t t UNUSED) { sim->mode(sim->self, SIM_RX); }
STUB void sx126x_set_tx(const void* c UNUSED, uint32_t t UNUSED) { sim->mode(sim->self, SIM_TX); }
STUB void sx126x_write_buffer(const void* c UNUSED, uint8_t o, const uint8_t* d, uint8_t n) {
    memcpy(sim->buffer + o, d, n);
}
STUB void sx126x_read_buffer(const void* c UNUSED, uint8_t o, uint8_t* d, uint8_t n) { memcpy(d, sim->buffer + o, n); }
STUB void sx126x_get_rx_buffer_status(const void* c UNUSED, sx126x_rx_buffer_status_t* s) {
    s->pld_len_in_bytes = sim->length;
    s->buffer_start_pointer = 0;
}
STUB void sx126x_get_lora_pkt_status(const void* c UNUSED, sx126x_pkt_status_lora_t* s) {
    s->rssi_pkt_in_dbm = sim->rssi;
    s->snr_pkt_in_db = sim->snr;
}
#endif

/* Bits of the SX126x interrupt register. */
#define SX126X_IRQ_NONE 0x0000U
#define SX126X_IRQ_TX_DONE 0x0001U
#define SX126X_IRQ_RX_DONE 0x0002U
#define SX126X_IRQ_PREAMBLE_DETECTED 0x0004U
#define SX126X_IRQ_HEADER_VALID 0x0010U
#define SX126X_IRQ_HEADER_ERROR 0x0020U
#define SX126X_IRQ_CRC_ERROR 0x0040U
#define SX126X_IRQ_ALL 0x03FFU
