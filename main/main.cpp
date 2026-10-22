#include "config.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char* TAG = "stealthmesh";

extern "C" void app_main(void) {
    ESP_LOGI(TAG, "StealthMesh node starting");
    ESP_LOGI(TAG, "E32 UART: TX=%d RX=%d, %d baud", E32_TX_PIN, E32_RX_PIN, E32_UART_BAUD);

    unsigned long uptime = 0;
    while (true) {
        ESP_LOGI(TAG, "alive, uptime %lu s", uptime);
        vTaskDelay(pdMS_TO_TICKS(5000));
        uptime += 5;
    }
}
