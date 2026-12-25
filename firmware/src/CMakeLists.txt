idf_component_register(
    SRCS "main.cpp" "stm32_protocol.cpp" "stm32_transport.cpp" "chat_protocol.cpp" "chat_app.cpp" "display.cpp" "screen_view.cpp"
         "card.cpp" "radio_hal.cpp" "security_core.cpp" "tamper_guard.cpp" "c6_peripherals.cpp" "device_web.cpp" "qr_code.cpp"
    INCLUDE_DIRS "." "../config"
    REQUIRES driver esp_adc esp_system esp_timer esp_hw_support esp_lcd nvs_flash nvs_sec_provider mbedtls bootloader_support
             esp_wifi esp_netif esp_event esp_http_server fatfs sdmmc esp_driver_sdspi wear_levelling esp_partition)
if(STEALTHMESH_PROFILE STREQUAL "release")
    target_compile_definitions(${COMPONENT_LIB} PRIVATE STEALTHMESH_PROFILE_RELEASE=1)
endif()
