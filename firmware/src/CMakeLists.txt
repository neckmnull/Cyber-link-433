if(IDF_TARGET STREQUAL "esp32c6")
    set(STEALTHMESH_SOURCES
        "main.cpp" "stm32_protocol.cpp" "stm32_transport.cpp" "chat_protocol.cpp" "chat_app.cpp"
        "display.cpp" "card.cpp" "radio_hal.cpp" "security_core.cpp" "tamper_guard.cpp" "c6_peripherals.cpp"
        "device_web.cpp" "qr_code.cpp")
    set(STEALTHMESH_REQUIRES
        driver esp_adc esp_system esp_timer esp_hw_support esp_lcd nvs_flash nvs_sec_provider mbedtls
        bootloader_support esp_wifi esp_netif esp_event esp_http_server u8g2
        fatfs sdmmc esp_driver_sdspi)
else()
    set(STEALTHMESH_SOURCES
        "main.cpp" "hardware.cpp" "legacy.cpp" "legacy_crypto.cpp" "web.cpp" "protocol.cpp")
    set(STEALTHMESH_REQUIRES
        driver esp_timer esp_wifi esp_netif esp_event esp_http_server nvs_flash mbedtls
        esp_system esp_rom esp_hw_support bootloader_support u8g2)
endif()

idf_component_register(
    SRCS ${STEALTHMESH_SOURCES}
    INCLUDE_DIRS "." "../config"
    REQUIRES ${STEALTHMESH_REQUIRES})
string(TOUPPER "${STEALTHMESH_PROFILE}" profile_upper)
target_compile_definitions(${COMPONENT_LIB} PRIVATE "STEALTHMESH_PROFILE_${profile_upper}=1")
if(IDF_TARGET STREQUAL "esp32c6")
    target_compile_definitions(${COMPONENT_LIB} PRIVATE STEALTHMESH_TARGET_ESP32C6=1)
endif()
target_compile_features(${COMPONENT_LIB} PUBLIC cxx_std_17)
