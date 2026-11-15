#pragma once

// ESP32-C6 -> плата E22-400MBH-SC (STM32 USART1, разъём CON2). Проверено на двух узлах 15.11.2026.
#define RADIO_UART_NUM 0
#define RADIO_UART_TX_PIN 16   // ESP32-C6 TX -> CON2-6 (MCU_RXD)
#define RADIO_UART_RX_PIN 17   // ESP32-C6 RX <- CON2-7 (MCU_TXD)

#define RADIO_UART_BAUD 115200
