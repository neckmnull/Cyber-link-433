// Cyber-link 433 BLACK RADIO POD bridge for the EBYTE E22-400MBH-SC (STM32F103C8T6 + E22-400M30S).
// Without an ESP32 it needs only power and works as a relay station of the mesh, see pod_mesh.h.
// Validates every 0xA5 + CRC-16 frame from USART1 (PA9 TX / PA10 RX, CON2 pins 7/6) before
// transmitting over LoRa so ROM boot text or UART noise never leaks on air, and answers local
// SRP v2 Smart Pod capability/config requests (0xE4 / 0xE6) over USART1.
#include "main.h"

#include <stdio.h>
#include <string.h>

#include "gpio.h"
#include "i2c.h"
#include "radio.h"
#include "pod_mesh.h"
#include "spi.h"
#include "tim.h"
#include "u8g2_hal.h"
#include "pod_oled.h"
#include "usb_device.h"

#define UART_BAUD 115200

UART_HandleTypeDef huart1;
static u8g2_t screen;
static uint8_t ring[1024];
static volatile uint16_t ring_head;
static volatile uint16_t ring_tail;
static volatile uint32_t uart_overflows;
static uint32_t sent_packets;
static uint32_t received_packets;
static int8_t last_rssi;
static int8_t last_snr;
static bool radio_ok;
static pod_filter_t uart_filter;
static pod_mesh_t mesh;
static uint8_t last_hops;

void SystemClock_Config(void);

void USART1_IRQHandler(void) {
    const uint32_t status = USART1->SR;
    const uint8_t byte = (uint8_t)USART1->DR;  // reading DR also clears an overrun
    if (!(status & USART_SR_RXNE)) return;
    const uint16_t next = (uint16_t)((ring_head + 1U) % sizeof(ring));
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

static void send_caps_response(uint8_t node, uint8_t event) {
    pod_caps_t caps;
    memset(&caps, 0, sizeof(caps));
    caps.mtu = POD_MAX_PAYLOAD;
    caps.air_bps = radio_air_bps();
    caps.freq_hz = radio_current_freq_hz();
    caps.power_dbm = radio_current_power_dbm();
    caps.last_rssi = last_rssi;
    caps.last_snr = last_snr;
    caps.flags = POD_FLAG_RSSI_SNR | POD_FLAG_FREQ_CTRL | POD_FLAG_PWR_CTRL |
                 POD_FLAG_SF_CTRL | POD_FLAG_ORDERED_TX | POD_FLAG_SOUND | POD_FLAG_MESH | event;
    pod_mesh_noise(&mesh, 0, HAL_GetTick());
    caps.hops = last_hops;
    caps.load = (uint8_t)(mesh.rush_ms * 7U / POD_MESH_RUSH_MS);
    caps.relay = mesh.on;
    caps.relayed = mesh.relayed;
    strncpy(caps.name, "E22-SX1268", sizeof(caps.name) - 1U);

    uint8_t resp[POD_MAX_FRAME];
    const uint16_t resp_len = pod_encode_caps_response(node, &caps, resp);
    HAL_UART_Transmit(&huart1, resp, resp_len, 200);
}

// Buzzer of the EBYTE board on PB3; TIM2 counts microseconds.
static uint32_t sound_until;
static bool sounding;

static void start_sound(uint16_t hz, uint16_t ms) {
    if (hz < 100U || hz > 10000U || ms == 0U || ms > 2000U) return;
    __HAL_TIM_SET_AUTORELOAD(&htim2, 1000000U / hz - 1U);
    __HAL_TIM_SET_COMPARE(&htim2, TIM_CHANNEL_2, 500000U / hz);
    buzzer_on();
    sound_until = HAL_GetTick() + ms;
    sounding = true;
}

static bool put_on_air(const uint8_t* air, uint8_t size, uint8_t quiet) {
    if (!radio_transmit(air, size, quiet)) return false;
    const uint32_t airtime = pod_airtime_ms(size, radio_current_sf());
    pod_mesh_spend(&mesh, airtime);
    pod_mesh_noise(&mesh, airtime, HAL_GetTick());
    usb_printf("tx %u bytes hops %u %d dBm\r\n", (unsigned)size, (unsigned)pod_air_hops(air), (int)radio_last_power_dbm());
    return true;
}

static void draw_screen(void) {
    if (!screen_ok) return;
    char line[28];
    u8g2_ClearBuffer(&screen);
    u8g2_SetFont(&screen, u8g2_font_profont12_mf);
    u8g2_DrawStr(&screen, 0, 11, "Cyber-Link POD E22");
    if (!radio_ok) {
        u8g2_DrawStr(&screen, 0, 27, "RADIO ERROR:");
        u8g2_DrawStr(&screen, 0, 39, "no SPI or TCXO");
    } else {
        const uint32_t freq = radio_current_freq_hz();
        snprintf(line, sizeof(line), "%lu.%03lu SF%u %ddBm", freq / 1000000UL, (freq / 1000UL) % 1000UL,
                 (unsigned)radio_current_sf(), (int)radio_last_power_dbm());
        u8g2_DrawStr(&screen, 0, 24, line);
        snprintf(line, sizeof(line), "TX %lu RX %lu %s %u", (unsigned long)sent_packets,
                 (unsigned long)received_packets, mesh.on ? "FWD" : "fwd off", (unsigned)mesh.relayed);
        u8g2_DrawStr(&screen, 0, 37, line);
        snprintf(line, sizeof(line), "DROP %lu OVF %lu", (unsigned long)uart_filter.bad_frames,
                 (unsigned long)(uart_overflows + radio_rx_drops()));
        u8g2_DrawStr(&screen, 0, 50, line);
        snprintf(line, sizeof(line), "RSSI %d SNR %d", (int)last_rssi, (int)last_snr);
        u8g2_DrawStr(&screen, 0, 63, line);
    }
    u8g2_SendBuffer(&screen);
}

// Resets the chip if the main loop stops for 4 s, for example in EBYTE's endless wait for BUSY.
static void watchdog_start(void) {
    IWDG->KR = 0xCCCCU;  // starts the 40 kHz clock that the next writes need
    IWDG->KR = 0x5555U;
    IWDG->PR = 4U;       // 40 kHz / 64
    IWDG->RLR = 2500U;
    while (IWDG->SR != 0U) {
    }
    IWDG->KR = 0xAAAAU;
}

int main(void) {
    HAL_Init();
    watchdog_start();
    SystemClock_Config();
    MX_GPIO_Init();
    MX_SPI1_Init();
    MX_USB_DEVICE_Init();
    MX_TIM2_Init();
    HAL_NVIC_SetPriority(EXTI3_IRQn, 2, 0);  // below USART1, see uart_init
    uart_init();
    pod_filter_init(&uart_filter);
    pod_mesh_init(&mesh, HAL_GetTick(), HAL_GetUIDw0() ^ (HAL_GetUIDw1() << 7U) ^ (HAL_GetUIDw2() << 13U));
    IWDG->KR = 0xAAAAU;
    radio_ok = radio_init();
    start_screen(&screen);
    draw_screen();
    pod_backoff_t backoff = {0};

    pod_event_t pending;
    bool has_pending_tx = false;
    uint32_t last_draw = 0;
    uint32_t last_init = HAL_GetTick();
    bool redraw = false;

    for (;;) {
        IWDG->KR = 0xAAAAU;
        if (sounding && (int32_t)(HAL_GetTick() - sound_until) >= 0) {
            buzzer_off();
            sounding = false;
        }
        if (!radio_ok) {
            ring_tail = ring_head;  // nothing can be sent; drop input instead of replaying it later
            if (HAL_GetTick() - last_init >= 5000U) {
                last_init = HAL_GetTick();
                radio_ok = radio_init();
                redraw = true;
            }
        } else {
            uint8_t chunk[64];
            size_t chunk_len = 0;
            while (ring_tail != ring_head && chunk_len < sizeof(chunk) &&
                   chunk_len + uart_filter.len < sizeof(uart_filter.buf)) {
                chunk[chunk_len++] = ring[ring_tail];
                ring_tail = (uint16_t)((ring_tail + 1U) % sizeof(ring));
            }
            if (chunk_len > 0U) {
                pod_filter_push(&uart_filter, chunk, chunk_len);
            }

            const bool busy = radio_busy();
            const bool ready = !busy && (has_pending_tx || uart_filter.len || pod_mesh_due(&mesh, radio_current_sf(), HAL_GetTick())) &&
                pod_can_send(&backoff, radio_receiving(), HAL_GetTick(), pod_mesh_dice(&mesh, SysTick->VAL ^ HAL_GetUIDw0()), pod_mesh_window_ms(&mesh));
            if (!has_pending_tx) {
                pod_event_t ev;
                while (pod_next_idle(&uart_filter, &ev, !ready)) {
                    if (ev.action == POD_ACTION_LOCAL_GET_CAPS) {
                        send_caps_response(ev.node, 0);
                        usb_printf("pod caps sent\r\n");
                        redraw = true;
                    } else if (ev.action == POD_ACTION_LOCAL_CONFIG) {
                        const bool ok = radio_reconfigure(ev.cfg_freq_hz, ev.cfg_power_dbm, ev.cfg_sf);
                        pod_mesh_power(&mesh, (uint8_t)(radio_current_power_dbm() - RADIO_POWER_MIN_DBM));
                        send_caps_response(ev.node, 0);
                        usb_printf("pod cfg %s f=%lu p=%d\r\n", ok ? "ok" : "reject",
                                   (unsigned long)ev.cfg_freq_hz, (int)ev.cfg_power_dbm);
                        redraw = true;
                    } else if (ev.action == POD_ACTION_LOCAL_SOUND) {
                        start_sound(ev.tone_hz, ev.tone_ms);
                    } else if (ev.action == POD_ACTION_LOCAL_RELAY) {
                        mesh.on = ev.relay;
                        send_caps_response(ev.node, 0);
                        redraw = true;
                    } else if (ev.action == POD_ACTION_LOCAL_TAKEN) {
                        pod_mesh_taken(&mesh, ev.taken_crc);
                    } else if (ev.action == POD_ACTION_LOCAL_ADDRESS) {
                        pod_mesh_rename(&mesh, ev.address);
                        pod_mesh_set_limit(&mesh, ev.limit);
                    } else if (ev.action == POD_ACTION_RF_TX) {
                        pending = ev;
                        has_pending_tx = true;
                        break;
                    }
                }
            }

            const uint32_t entropy = SysTick->VAL ^ HAL_GetUIDw0();
            uint8_t air[POD_MAX_AIR];
            if (mesh.got_ready && !busy && !radio_receiving()) {  // the neighbour waits only a moment for it
                mesh.got_ready = !put_on_air(mesh.got, POD_AIR_GOT_SIZE, pod_mesh_louder(mesh.quiet[pod_mesh_mark(pod_air_next(mesh.got))], 3U));
            } else if (has_pending_tx && ready && !radio_receiving()) {
                const uint8_t size = pod_mesh_wrap(&mesh, pending.raw_frame, pending.raw_len, radio_current_sf(),
                                                   HAL_GetTick(), entropy, air);
                if (put_on_air(air, size, mesh.power_quiet)) {
                    sent_packets++;
                    if (pending.raw_len > POD_HEADER_SIZE + POD_CRC_SIZE &&
                        pending.raw_frame[POD_HEADER_SIZE] == POD_ENV_SOS && radio_current_sf() == RADIO_SF_NEAR) {
                        send_caps_response(pending.node, POD_FLAG_SOS_TX);
                    }
                    has_pending_tx = false;
                    redraw = true;
                }
            } else if (!has_pending_tx && ready && !radio_receiving()) {
                pod_relay_t* relay = pod_mesh_due(&mesh, radio_current_sf(), HAL_GetTick());
                if (relay) {
                    const bool others = pod_air_hops(relay->air) != 0U;  // not our own packet once more
                    const uint8_t size = pod_mesh_forward(&mesh, relay, HAL_GetTick(), entropy, air);
                    if (put_on_air(air, size, mesh.power_quiet) && others) mesh.relayed++;
                    redraw = true;
                }
            }
        }

        uint8_t incoming[255];
        uint8_t incoming_length = 0;
        const uint8_t spoiled = radio_take_spoiled();
        if (spoiled) pod_mesh_noise(&mesh, pod_airtime_ms(spoiled, radio_current_sf()), HAL_GetTick());
        if (radio_ok && radio_take(incoming, &incoming_length, &last_rssi, &last_snr)) {
            pod_mesh_noise(&mesh, pod_airtime_ms(incoming_length, radio_current_sf()), HAL_GetTick());
            uint8_t frame[POD_MAX_FRAME];
            const uint16_t size = pod_mesh_receive(&mesh, incoming, incoming_length, radio_current_sf(), last_snr,
                                                   HAL_GetTick(), SysTick->VAL ^ HAL_GetUIDw0(), frame);
            if (size) {
                last_hops = pod_air_hops(incoming);
                send_caps_response(frame[2], 0);  // first, so the ESP32 knows the way and the signal of this packet
                HAL_UART_Transmit(&huart1, frame, size, 200);
            }
            gpio_led_rx_off();
            usb_printf("rx %u bytes rssi %d snr %d\r\n", incoming_length, (int)last_rssi, (int)last_snr);
            received_packets++;
            redraw = true;
        }

        if (redraw && HAL_GetTick() - last_draw >= 200U) {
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
