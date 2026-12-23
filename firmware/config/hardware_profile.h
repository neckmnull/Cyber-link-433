#pragma once

// Provisional ESP32-C3 compile target, NOT a verified physical board selection.
// GPIO20/21 overlap UART0: use IDF USB Serial/JTAG console (GPIO18/19).
#define BUZZER_PIN 10
#define ECO_SWITCH_PIN 1
#define E32_TX 21  // MCU TX -> radio RX
#define E32_RX 20  // MCU RX <- radio TX
#define E32_M0 3
#define E32_M1 4
#define E32_AUX 7
#define OLED_SCL 6
#define OLED_SDA 5