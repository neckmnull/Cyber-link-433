#pragma once

#include <cstddef>
#include <cstdint>

// The microSD card: the dictionaries, only read, and the talk. Without it everything works, texts are longer and
// only the last entries of the talk are kept.
namespace card {

// Between spi_bus_initialize() and the first transfer to the screen: until then the card is not in the SPI
// mode and may answer to the traffic of its neighbour.
void mount();
// The size of WORDS.DIC, 0 if there is none.
uint32_t open();
bool read(uint32_t offset, uint8_t* out, size_t size);

// The file of the talk; it is created if there is none.
bool history_open(const char* name, uint32_t& size);
bool history_read(uint32_t offset, uint8_t* out, size_t size);
// Returns when the data is on the card.
bool history_write(uint32_t offset, const uint8_t* data, size_t size);
void history_remove(const char* name);

} // namespace card
