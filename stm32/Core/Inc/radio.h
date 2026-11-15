#pragma once

#include <stdbool.h>
#include <stdint.h>

// SX1268 inside the E22-400M30S: LoRa 433.125 MHz, SF7, BW 125 kHz, CR 4/5.
#define RADIO_FREQ_HZ 433125000UL
// Chip output power. EBYTE's table for the 30 dBm module: -5 dBm here is about 10 dBm (10 mW) at the antenna.
#define RADIO_POWER_DBM (-5)

bool radio_init(void);
bool radio_busy(void);
// Starts sending one packet (1-255 bytes); returns false while the previous one is still on air.
bool radio_transmit(const uint8_t* data, uint8_t length);
// Takes the last received packet, if any.
bool radio_take(uint8_t* data, uint8_t* length, int8_t* rssi, int8_t* snr);
