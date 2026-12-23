#include <cstdio>
#include "build_config.h"

#if defined(STEALTHMESH_TARGET_ESP32C6)
#include "chat_app.h"
#include "hardware_profile_c6.h"
#else
#include "legacy.h"
#endif

extern "C" void app_main() {
#if defined(STEALTHMESH_TARGET_ESP32C6)
    std::printf("Cyber Link ESP-IDF | profile=%s | hardware=ESP32-C6-LCD-1.47\n",
                STEALTHMESH_PROFILE_NAME);
#if STEALTHMESH_C6_ENABLE_STM32_TRANSPORT
#if !STEALTHMESH_C6_PINOUT_CONFIRMED
#error "C6 STM32 transport requires verified board pinout"
#endif
    // The chat uses channel A only; channel B stays free for a bench radio.
    const stm32::UartConfig radio = {
        STM32_A_UART_NUM, STM32_A_TX_GPIO, STM32_A_RX_GPIO, STM32_UART_BAUD,
        STM32_UART_RX_BUFFER_SIZE, STM32_UART_TX_BUFFER_SIZE};
    const uint8_t self = STEALTHMESH_C6_NODE_ID;
    const uint8_t peer = self == 1 ? 2 : 1;
    const esp_err_t result = chat_app::start(radio, self, peer);
    if (result != ESP_OK) {
        std::printf("Chat disabled after init error=%s\n", esp_err_to_name(result));
        return;
    }
    std::puts("CHAT_READY: encrypted chat, pair the two radios first");
#else
    std::puts("C6_READY: STM32 transport disabled pending verified pinout and contract");
#endif
#else
    std::printf("Cyber Link ESP-IDF | profile=%s | hardware=unverified\n",
                STEALTHMESH_PROFILE_NAME);
#if STEALTHMESH_ENABLE_LEGACY
    legacy::run();
#else
    std::puts("BASELINE_READY: legacy disabled; Wi-Fi and radio not started");
#endif
#endif
}