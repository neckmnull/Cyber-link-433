#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

// The vendor byte callback waits forever for an absent SSD1306. Disable the optional display on error.
static bool screen_ok;
static uint8_t screen_byte(u8x8_t* dev, uint8_t msg, uint8_t len, void* data) {
    (void)dev;
    static uint8_t buf[256];
    static uint16_t used;
    if (!screen_ok) return 0;
    if (msg == U8X8_MSG_BYTE_START_TRANSFER) used = 0;
    if (msg == U8X8_MSG_BYTE_SEND) {
        if (used + len > sizeof(buf)) {
            screen_ok = false;
            return 0;
        }
        memcpy(buf + used, data, len);
        used += len;
    }
    if (msg == U8X8_MSG_BYTE_END_TRANSFER && used) {
        screen_ok = HAL_I2C_Master_Transmit(&hi2c2, 0x78, buf, used, 25) == HAL_OK;
    }
    return screen_ok;
}

static uint8_t screen_delay(u8x8_t* dev, uint8_t msg, uint8_t len, void* data) {
    (void)dev;
    (void)data;
    if (msg == U8X8_MSG_DELAY_MILLI) HAL_Delay(len);
    return 1;
}

static void start_screen(u8g2_t* dev) {
    MX_I2C2_Init();
    screen_ok = HAL_I2C_IsDeviceReady(&hi2c2, 0x78, 1, 25) == HAL_OK;
    if (screen_ok) {
        u8g2_Setup_ssd1306_i2c_128x64_noname_f(dev, U8G2_R1, screen_byte, screen_delay);
        u8g2_InitDisplay(dev);
        u8g2_SetPowerSave(dev, 0);
    }
}
