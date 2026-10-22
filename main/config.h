#pragma once

// Предварительная распиновка ESP32-C6 -> плата E22-400MBH-SC (STM32). Уточняется в спринте 2.
#define RADIO_UART_TX_PIN 16   // ESP32-C6 TX -> STM32 RX
#define RADIO_UART_RX_PIN 17   // ESP32-C6 RX <- STM32 TX

#define RADIO_UART_BAUD 115200
