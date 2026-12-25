#pragma once

#include <stdbool.h>
#include <stdint.h>

// SX1268 inside the E22-400M30S: LoRa 433.175 MHz (37.5 kHz guard inside RU 433.075-434.79 MHz),
// BW 125 kHz, CR 4/5; SF7 by default, SF9 for range (about +5 dB, 3 times longer on air).
#define RADIO_FREQ_HZ 433175000UL
#define RADIO_FREQ_MIN_HZ 433075000UL
#define RADIO_FREQ_MAX_HZ 434790000UL
// Chip output power. EBYTE's table for the 30 dBm module: -5 dBm here is about 10 dBm (10 mW) at the antenna.
#define RADIO_POWER_DBM (-5)
#define RADIO_POWER_MIN_DBM (-9)
// EBYTE's table again: 20 dBm here is the full 30 dBm (1 W) of the module, more only overloads its amplifier. Only when the ESP32 asks for it: it does so in the callsign mode, because without
// a licence the local limit is 10-20 mW. The board then needs about 0.7 A at 5 V and must have its antenna.
#define RADIO_POWER_MAX_DBM 20
#define RADIO_SF_NEAR 7U
#define RADIO_SF_FAR 9U

static inline uint32_t radio_rx_limit_ms(uint8_t sf, bool header) {
    return (sf == RADIO_SF_FAR ? 4U : 1U) * (header ? 450U : 60U);
}

bool radio_init(void);
// True while a packet is being sent. Recovers by itself if the chip never reports the end.
bool radio_busy(void);
// True while a packet seems to be arriving: sending now would destroy it.
bool radio_receiving(void);
// Returns false if a value is outside the limits above or a packet is being sent.
bool radio_reconfigure(uint32_t freq_hz, int8_t power_dbm, uint8_t sf);
uint32_t radio_air_bps(void);
uint8_t radio_current_sf(void);
uint32_t radio_current_freq_hz(void);
int8_t radio_current_power_dbm(void);
// Starts sending one packet (1-255 bytes) with `quiet` dB less than the set power; returns false while the
// previous one is still on air.
bool radio_transmit(const uint8_t* data, uint8_t length, uint8_t quiet);
// Power of the last packet.
int8_t radio_last_power_dbm(void);
// Takes the oldest received packet from the 4-slot RX ring queue, if any.
bool radio_take(uint8_t* data, uint8_t* length, int8_t* rssi, int8_t* snr);
uint32_t radio_rx_drops(void);
// Length of the last packet that came with a wrong CRC, 0 if there was none since the last call.
uint8_t radio_take_spoiled(void);
