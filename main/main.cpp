// Cyber-link 433: two-node text chat. The ESP32-C6 talks to the E22-400MBH-SC radio board over UART;
// type a message in the USB console (idf.py monitor), it shows on both displays.
#include <cstdio>

#include "chat_app.h"
#include "config.h"
#include "sdkconfig.h"

extern "C" void app_main() {
    const stm32::UartConfig radio = {RADIO_UART_NUM, RADIO_UART_TX_PIN, RADIO_UART_RX_PIN,
                                     RADIO_UART_BAUD, 1024, 1024};
    const uint8_t self = CONFIG_CYBERLINK_NODE_ID;
    const esp_err_t result = chat_app::start(radio, self, self == 1 ? 2 : 1);
    if (result != ESP_OK) std::printf("Chat failed to start: %s\n", esp_err_to_name(result));
}
