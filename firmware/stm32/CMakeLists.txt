# STM32F103 radio bridge for the EBYTE E22-400MBH-SC board.
# Needs arm-none-eabi-gcc on PATH and EBYTE's example project for this board
# (HAL, USB CDC, SX126x driver, u8g2); its path is E22_KIT.
cmake_minimum_required(VERSION 3.20)
set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_PROCESSOR arm)
set(CMAKE_C_COMPILER arm-none-eabi-gcc)
set(CMAKE_ASM_COMPILER arm-none-eabi-gcc)
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)
project(e22_bridge C ASM)

set(E22_KIT "C:/stm32/e22_kit/project" CACHE PATH "EBYTE E22-400MBH-SC example project")
if(NOT EXISTS "${E22_KIT}/project.ioc")
    message(FATAL_ERROR "EBYTE example project not found: E22_KIT=${E22_KIT}")
endif()

# EBYTE board support; their main.c and e22_demo.c (menu demo) are replaced by Core/Src.
set(VENDOR_CORE gpio.c i2c.c spi.c tim.c key.c e22_hal.c u8g2_hal.c
    stm32f1xx_it.c stm32f1xx_hal_msp.c system_stm32f1xx.c)
list(TRANSFORM VENDOR_CORE PREPEND "${E22_KIT}/Core/Src/")
file(GLOB HAL_SOURCES "${E22_KIT}/Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal*.c"
    "${E22_KIT}/Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_ll_usb.c")
list(FILTER HAL_SOURCES EXCLUDE REGEX "template")
file(GLOB USB_SOURCES
    "${E22_KIT}/USB_DEVICE/App/*.c"
    "${E22_KIT}/USB_DEVICE/Target/*.c"
    "${E22_KIT}/Middlewares/ST/STM32_USB_Device_Library/Core/Src/*.c"
    "${E22_KIT}/Middlewares/ST/STM32_USB_Device_Library/Class/CDC/Src/*.c")
list(FILTER USB_SOURCES EXCLUDE REGEX "template")
file(GLOB U8G2_SOURCES "${E22_KIT}/Middlewares/u8g2Lib/src/*.c")

add_executable(e22_bridge
    Core/Src/main.c
    Core/Src/radio.c
    ${VENDOR_CORE} ${HAL_SOURCES} ${USB_SOURCES} ${U8G2_SOURCES}
    "${E22_KIT}/Drivers/sx126x_driver/src/sx126x.c"
    "${E22_KIT}/Drivers/CMSIS/Device/ST/STM32F1xx/Source/Templates/gcc/startup_stm32f103xb.s")
set_target_properties(e22_bridge PROPERTIES SUFFIX ".elf")

# Core/Inc comes first so its stm32f1xx_hal_conf.h (UART enabled) replaces EBYTE's.
target_include_directories(e22_bridge PRIVATE
    Core/Inc
    "${E22_KIT}/Core/Inc"
    "${E22_KIT}/Drivers/STM32F1xx_HAL_Driver/Inc"
    "${E22_KIT}/Drivers/STM32F1xx_HAL_Driver/Inc/Legacy"
    "${E22_KIT}/Drivers/CMSIS/Device/ST/STM32F1xx/Include"
    "${E22_KIT}/Drivers/CMSIS/Include"
    "${E22_KIT}/Drivers/sx126x_driver/src"
    "${E22_KIT}/USB_DEVICE/App"
    "${E22_KIT}/USB_DEVICE/Target"
    "${E22_KIT}/Middlewares/ST/STM32_USB_Device_Library/Core/Inc"
    "${E22_KIT}/Middlewares/ST/STM32_USB_Device_Library/Class/CDC/Inc"
    "${E22_KIT}/Middlewares/u8g2Lib/inc"
    "${E22_KIT}/Middlewares/MultMenu/application"
    "${E22_KIT}/Middlewares/MultMenu/disp"
    "${E22_KIT}/Middlewares/MultMenu/menu")
target_compile_definitions(e22_bridge PRIVATE USE_HAL_DRIVER STM32F103xB)
set(MCU_FLAGS -mcpu=cortex-m3 -mthumb)
target_compile_options(e22_bridge PRIVATE ${MCU_FLAGS} -Os -g -ffunction-sections -fdata-sections
    $<$<COMPILE_LANGUAGE:C>:-std=gnu11 -Wall>)
target_link_options(e22_bridge PRIVATE ${MCU_FLAGS}
    -T${CMAKE_CURRENT_SOURCE_DIR}/STM32F103C8Tx_FLASH.ld
    -specs=nano.specs -specs=nosys.specs
    -Wl,--gc-sections -Wl,--print-memory-usage
    -Wl,-Map=${CMAKE_CURRENT_BINARY_DIR}/e22_bridge.map)
add_custom_command(TARGET e22_bridge POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:e22_bridge> ${CMAKE_CURRENT_BINARY_DIR}/e22_bridge.bin)
