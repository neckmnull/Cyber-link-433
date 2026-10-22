#include "config.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char* TAG = "cyberlink";

extern "C" void app_main(void) {
    ESP_LOGI(TAG, "Cyber-link 433 node starting");
    ESP_LOGI(TAG, "Radio UART: TX=%d RX=%d, %d baud", RADIO_UART_TX_PIN, RADIO_UART_RX_PIN, RADIO_UART_BAUD);

    unsigned long uptime = 0;
    while (true) {
        ESP_LOGI(TAG, "alive, uptime %lu s", uptime);
        vTaskDelay(pdMS_TO_TICKS(5000));
        uptime += 5;
    }
}
