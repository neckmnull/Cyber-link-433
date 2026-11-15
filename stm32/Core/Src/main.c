// Cyber-link 433 radio bridge for the EBYTE E22-400MBH-SC (STM32F103C8T6 + E22-400M30S).
// Bytes from USART1 (PA9 TX / PA10 RX, CON2 pins 7/6) go out as one LoRa packet after a short
// pause; received packets are written back to USART1. The OLED shows settings and counters,
// and the USB port (COM10) prints one line per packet for debugging.
#include "main.h"

#include <stdio.h>

#include "gpio.h"
#include "i2c.h"
#include "radio.h"
#include "spi.h"
#include "u8g2_hal.h"
#include "usb_device.h"

#define UART_BAUD 115200
#define PACKET_GAP_MS 5  // a pause this long in the UART stream ends a packet
#define PACKET_MAX 250

UART_HandleTypeDef huart1;
static u8g2_t screen;
static uint8_t ring[512];
static volatile uint16_t ring_head;
static volatile uint16_t ring_tail;
static volatile uint32_t uart_overflows;
static uint32_t sent_packets;
static uint32_t received_packets;
static int8_t last_rssi;
static int8_t last_snr;
static bool radio_ok;

void SystemClock_Config(void);

void USART1_IRQHandler(void) {
    const uint32_t status = USART1->SR;
    const uint8_t byte = (uint8_t)USART1->DR;  // reading DR also clears an overrun
    if (!(status & USART_SR_RXNE)) return;
    const uint16_t next = (uint16_t)((ring_head + 1) % sizeof(ring));
    if (next == ring_tail) {
        uart_overflows++;
        return;
    }
    ring[ring_head] = byte;
    ring_head = next;
}

static void uart_init(void) {
    __HAL_RCC_USART1_CLK_ENABLE();
    __HAL_RCC_GPIOA_CLK_ENABLE();
    GPIO_InitTypeDef pin = {0};
    pin.Pin = GPIO_PIN_9;
    pin.Mode = GPIO_MODE_AF_PP;
    pin.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(GPIOA, &pin);
    pin.Pin = GPIO_PIN_10;
    pin.Mode = GPIO_MODE_INPUT;
    pin.Pull = GPIO_PULLUP;
    HAL_GPIO_Init(GPIOA, &pin);

    huart1.Instance = USART1;
    huart1.Init.BaudRate = UART_BAUD;
    huart1.Init.WordLength = UART_WORDLENGTH_8B;
    huart1.Init.StopBits = UART_STOPBITS_1;
    huart1.Init.Parity = UART_PARITY_NONE;
    huart1.Init.Mode = UART_MODE_TX_RX;
    huart1.Init.HwFlowCtl = UART_HWCONTROL_NONE;
    huart1.Init.OverSampling = UART_OVERSAMPLING_16;
    if (HAL_UART_Init(&huart1) != HAL_OK) Error_Handler();
    __HAL_UART_ENABLE_IT(&huart1, UART_IT_RXNE);
    // Highest priority: one byte arrives every 87 us, and the radio interrupt can take longer.
    HAL_NVIC_SetPriority(USART1_IRQn, 0, 0);
    HAL_NVIC_EnableIRQ(USART1_IRQn);
}

static void draw_screen(void) {
    char line[24];
    u8g2_ClearBuffer(&screen);
    u8g2_SetFont(&screen, u8g2_font_profont12_mf);
    u8g2_DrawStr(&screen, 0, 11, "Cyber-link 433 STM32");
    if (!radio_ok) {
        u8g2_DrawStr(&screen, 0, 27, "RADIO ERROR:");
        u8g2_DrawStr(&screen, 0, 39, "no SPI or TCXO");
    } else {
        snprintf(line, sizeof(line), "%lu.%03lu SF7 ~10dBm", RADIO_FREQ_HZ / 1000000UL,
                 (RADIO_FREQ_HZ / 1000UL) % 1000UL);
        u8g2_DrawStr(&screen, 0, 24, line);
        snprintf(line, sizeof(line), "UART>RF %lu", (unsigned long)sent_packets);
        u8g2_DrawStr(&screen, 0, 37, line);
        snprintf(line, sizeof(line), "RF>UART %lu", (unsigned long)received_packets);
        u8g2_DrawStr(&screen, 0, 50, line);
        snprintf(line, sizeof(line), "RSSI %d SNR %d", last_rssi, last_snr);
        u8g2_DrawStr(&screen, 0, 63, line);
    }
    if (uart_overflows) {
        snprintf(line, sizeof(line), "ovf %lu", (unsigned long)uart_overflows);
        u8g2_DrawStr(&screen, 80, 37, line);
    }
    u8g2_SendBuffer(&screen);
}

int main(void) {
    HAL_Init();
    SystemClock_Config();
    MX_GPIO_Init();
    MX_I2C2_Init();
    MX_SPI1_Init();
    MX_USB_DEVICE_Init();
    HAL_NVIC_SetPriority(EXTI3_IRQn, 2, 0);  // below USART1, see uart_init
    uart_init();
    u8g2Init(&screen);
    radio_ok = radio_init();
    draw_screen();

    uint8_t packet[PACKET_MAX];
    uint16_t length = 0;
    uint32_t last_byte = 0;
    uint32_t last_draw = 0;
    bool redraw = false;
    for (;;) {
        if (!radio_ok) {
            ring_tail = ring_head;  // nothing can be sent; drop input instead of replaying it later
        } else if (!radio_busy()) {
            while (ring_tail != ring_head && length < PACKET_MAX) {
                packet[length++] = ring[ring_tail];
                ring_tail = (uint16_t)((ring_tail + 1) % sizeof(ring));
                last_byte = HAL_GetTick();
            }
            if (length && (length == PACKET_MAX || HAL_GetTick() - last_byte >= PACKET_GAP_MS) &&
                radio_transmit(packet, (uint8_t)length)) {
                usb_printf("tx %u bytes\r\n", length);
                sent_packets++;
                length = 0;
                redraw = true;
            }
        }

        uint8_t incoming[255];
        uint8_t incoming_length = 0;
        if (radio_take(incoming, &incoming_length, &last_rssi, &last_snr)) {
            HAL_UART_Transmit(&huart1, incoming, incoming_length, 200);
            gpio_led_rx_off();
            usb_printf("rx %u bytes rssi %d snr %d\r\n", incoming_length, last_rssi, last_snr);
            received_packets++;
            redraw = true;
        }

        if (redraw && HAL_GetTick() - last_draw >= 200) {
            draw_screen();
            last_draw = HAL_GetTick();
            redraw = false;
        }
    }
}

// Same clock tree as the EBYTE example: 8 MHz HSE x9 = 72 MHz, USB at 48 MHz.
void SystemClock_Config(void) {
    RCC_OscInitTypeDef osc = {0};
    osc.OscillatorType = RCC_OSCILLATORTYPE_HSE;
    osc.HSEState = RCC_HSE_ON;
    osc.HSEPredivValue = RCC_HSE_PREDIV_DIV1;
    osc.HSIState = RCC_HSI_ON;
    osc.PLL.PLLState = RCC_PLL_ON;
    osc.PLL.PLLSource = RCC_PLLSOURCE_HSE;
    osc.PLL.PLLMUL = RCC_PLL_MUL9;
    if (HAL_RCC_OscConfig(&osc) != HAL_OK) Error_Handler();

    RCC_ClkInitTypeDef clocks = {0};
    clocks.ClockType = RCC_CLOCKTYPE_HCLK | RCC_CLOCKTYPE_SYSCLK | RCC_CLOCKTYPE_PCLK1 | RCC_CLOCKTYPE_PCLK2;
    clocks.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
    clocks.AHBCLKDivider = RCC_SYSCLK_DIV1;
    clocks.APB1CLKDivider = RCC_HCLK_DIV2;
    clocks.APB2CLKDivider = RCC_HCLK_DIV1;
    if (HAL_RCC_ClockConfig(&clocks, FLASH_LATENCY_2) != HAL_OK) Error_Handler();

    RCC_PeriphCLKInitTypeDef usb = {0};
    usb.PeriphClockSelection = RCC_PERIPHCLK_USB;
    usb.UsbClockSelection = RCC_USBCLKSOURCE_PLL_DIV1_5;
    if (HAL_RCCEx_PeriphCLKConfig(&usb) != HAL_OK) Error_Handler();
}

void Error_Handler(void) {
    __disable_irq();
    for (;;) {
    }
}
