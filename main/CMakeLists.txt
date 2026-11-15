idf_component_register(
    SRCS "main.cpp" "chat_app.cpp" "chat_protocol.cpp" "stm32_protocol.cpp" "stm32_transport.cpp"
         "display.cpp"
    INCLUDE_DIRS "."
    REQUIRES driver esp_timer esp_lcd esp_hw_support esp_system u8g2)
target_compile_features(${COMPONENT_LIB} PUBLIC cxx_std_17)
