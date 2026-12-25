#include <cstdio>

#include "build_config.h"
#include "chat_app.h"

extern "C" void app_main() {
    std::printf("Cyber Link ESP-IDF | profile=%s | hardware=ESP32-C6-LCD-1.47\n", STEALTHMESH_PROFILE_NAME);
    const esp_err_t result = chat_app::start();
    if (result != ESP_OK) {
        std::printf("Chat disabled after init error=%s\n", esp_err_to_name(result));
        return;
    }
    std::puts("CHAT_READY: encrypted chat, pair the two radios first");
}
