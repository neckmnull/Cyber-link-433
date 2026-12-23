#pragma once

// Waveshare ESP32-C6-LCD-1.47 RED CORE board contract (verified 2x9 = 18-pin U2 header).
//
// Onboard peripherals reserved by Waveshare (do NOT reuse externally):
//   ST7789 LCD: IO6 (MOSI), IO7 (SCLK), IO14 (CS), IO15 (DC), IO21 (RST), IO22 (BL, LEDC_TIMER_0)
//   microSD (inside RED CORE cocoon): IO4 (CS, U2-17), IO5 (MISO, U2-18), shared IO6/IO7 (SPI2)
//   WS2812 RGB LED: IO8 | BOOT button: IO9 (U2-1, silkscreen "9") | USB-Serial-JTAG: IO12/IO13 (U2-6/7)
//   Header U2 silkscreen (back view, USB-C top):
//     Left  (top->bot): 5V, GND, 3V3, 0, 1, 2, 3, 4(SD), 5(SD)
//     Right (top->bot): TXD(IO16, 499R series), RXD(IO17), 13(D+), 12(D-), 23, 20, 19, 18, 9(BOOT)
//   Note: IO10 and IO11 are NOT broken out on ESP32-C6FH4 / Waveshare ESP32-C6-LCD-1.47!

#ifndef STEALTHMESH_C6_PINOUT_CONFIRMED
#ifdef CONFIG_STEALTHMESH_C6_PINOUT_CONFIRMED
#define STEALTHMESH_C6_PINOUT_CONFIRMED 1
#else
#define STEALTHMESH_C6_PINOUT_CONFIRMED 0
#endif
#endif

// Primary RED <-> BLACK Radio Bay UART (6-pin modular pod connector through 1 kOhm + MTS-202 DPDT).
// Uses UART1 on GPIO18 (TX -> E22 PA10/CON2-6) and GPIO19 (RX <- E22 PA9/CON2-7) so IO16 ROM logs
// can never leak into the 433 MHz transmitter.
#define RED_RADIO_UART_NUM 1
#define RED_RADIO_TX_GPIO 18
#define RED_RADIO_RX_GPIO 19

#define STM32_A_UART_NUM RED_RADIO_UART_NUM
#define STM32_A_TX_GPIO RED_RADIO_TX_GPIO
#define STM32_A_RX_GPIO RED_RADIO_RX_GPIO
#define STM32_A_NODE_ID 1

// Optional secondary bench channel kept separate from IO16.
#define STM32_B_UART_NUM 0
#define STM32_B_TX_GPIO 20
#define STM32_B_RX_GPIO 17
#define STM32_B_NODE_ID 2

#define STM32_UART_BAUD 115200
#define STM32_UART_RX_BUFFER_SIZE 1024
#define STM32_UART_TX_BUFFER_SIZE 1024

// Physical Anti-Tamper (0.01mm copper cocoon + CD4013BE CR2032 cold latch + PANIC button).
#define RED_TAMPER_ADC_GPIO 0    // ADC1_CH0 / LP_GPIO0: 2.2k/1k bridge + 0.01mm loop + PANIC to GND
#define RED_TAMPER_LATCH_GPIO 1  // ADC1_CH1 / LP_GPIO1: CD4013BE [Q1,Q2] DAC read + 2.5ms ARM pulse

// Modular 18650 Power Pod Telemetry (3 active wires: +5.05V, GND, V_BAT_SENSE):
//   1S2P 18650 (3.0..4.2V) -> 100 kOhm (Pod) -> Wire #3 -> IO3 (ADC1_CH3) -> 100 kOhm + 100 nF -> GND
//   Dedicated CHRG flag pin is disabled (-1) because all 18 pins of Waveshare ESP32-C6-LCD-1.47 are assigned.
#define RED_BAT_ADC_GPIO 3       // ADC1_CH3: 1:2 battery divider (1500..2100 mV -> 3.00..4.20 V)
#define RED_BAT_CHRG_GPIO (-1)   // Disabled on 18-pin Waveshare C6 (use TP4056 LEDs + live IO3 voltage)

// UX Peripherals inside RED CORE (zero conflicts with LCD/SD/Radio Bay on 18-pin Waveshare C6).
#define RED_BUZZER_GPIO 2        // Passive buzzer via NPN switch on LEDC_TIMER_1 / CH_1 (silkscreen "2")
#define RED_VIBRO_GPIO 23        // 3V smartphone vibromotor via NPN switch + 1N4148 (silkscreen "23")
#define RED_ENC_SW_GPIO 16       // EC11 push switch on silkscreen "TXD" (U2-9, onboard R11=499R safe limit!)
#define RED_ENC_A_GPIO 17        // EC11 quadrature phase A on silkscreen "RXD" (U2-8, internal pull-up)
#define RED_ENC_B_GPIO 20        // EC11 quadrature phase B on silkscreen "20" (U2-4, internal pull-up)
#define RED_PAIR_BTN_GPIO 9      // Onboard BOOT button: short=PAIR, long=Stealth Silent
#define RED_RGB_GPIO 8           // Onboard WS2812 status LED
#define RED_SD_CS_GPIO 4         // Onboard microSD CS (inside tamper cocoon)
#define RED_SD_MISO_GPIO 5       // Onboard microSD MISO on SPI2
