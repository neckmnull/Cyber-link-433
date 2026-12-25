#pragma once

#include <cstddef>
#include <cstdint>

// The microSD card: the dictionaries, only read, the talk and the Android app. Without it everything works, texts are
// longer and the talk is kept in the flash of the chip, the last files of it.
namespace card {

// Between spi_bus_initialize() and the first transfer to the screen: until then the card is not in the SPI
// mode and may answer to the traffic of its neighbour.
void mount();
// The size of WORDS.DIC, 0 if there is none.
uint32_t open();
bool read(uint32_t offset, uint8_t* out, size_t size);

// The talk is a row of files NAME.000, NAME.001... On the card all of them stay, in the flash the last two.
// False: there is no place at all.
bool history_files(const char* name, uint32_t& oldest, uint32_t& newest);
// The file for new entries; it is created if there is none.
bool history_open(const char* name, uint32_t file, uint32_t& size);
bool history_read(uint32_t file, uint32_t offset, uint8_t* out, size_t size);
// Returns when the data is really written.
bool history_write(uint32_t file, uint32_t offset, const uint8_t* data, size_t size);
void history_remove(const char* name); // everywhere
bool history_on_card();
// The card has stopped taking data: from now on the talk goes to the flash. False if that is impossible.
bool history_to_flash();
bool refuses(); // there is a card, but it is full or write-protected

// What the flash has kept while the card was away. Nothing unless the talk is on the card again.
bool spare_files(uint32_t& oldest, uint32_t& newest);
bool spare_read(uint32_t file, uint32_t offset, uint8_t* out, size_t size);
void spare_remove();

// CYBERLNK.APK, the Android app for a phone without the internet; read from the beginning to the end.
uint32_t app_open(); // its size, 0 if there is none
bool app_read(uint8_t* out, size_t size);
void app_close();

} // namespace card
