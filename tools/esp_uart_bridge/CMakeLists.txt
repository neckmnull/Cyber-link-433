# ESP32-C6 USB-to-UART bridge used to flash the radio board's STM32 through its ROM bootloader.
cmake_minimum_required(VERSION 3.16)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(esp_uart_bridge)
