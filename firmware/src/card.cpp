#include "card.h"

#include <cstdio>
#include <initializer_list>
#include <string>

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include "driver/sdspi_host.h"
#include "esp_log.h"
#include "esp_vfs_fat.h"
#include "sdmmc_cmd.h"

#include "hardware_profile_c6.h"

namespace card {
namespace {

constexpr gpio_num_t cs = static_cast<gpio_num_t>(RED_SD_CS_GPIO);
int file = -1, history = -1;

uint32_t size_of(int opened) {
    struct stat info = {};
    return opened >= 0 && fstat(opened, &info) == 0 && info.st_size >= 0 && info.st_size <= 0x7FFFFFFF ? static_cast<uint32_t>(info.st_size) : 0;
}

std::string history_path;

void history_close() {
    if (history >= 0) ::close(history);
    history = -1;
}

// After one error FatFs refuses this file for good, so it is opened again and gets a second chance.
template <class Action>
bool twice(Action action) {
    if (history >= 0 && action()) return true;
    if (history < 0) return false;
    history_close();
    history = ::open(history_path.c_str(), O_RDWR);
    return history >= 0 && action();
}

} // namespace

void mount() {
    // The dev profile logs at debug level, and these print several lines per transfer.
    for (const char* tag : {"sdspi_host", "sdspi_transaction", "sdmmc_cmd", "sdmmc_common", "sdmmc_init"}) esp_log_level_set(tag, ESP_LOG_INFO);

    gpio_set_pull_mode(static_cast<gpio_num_t>(RED_SD_MISO_GPIO), GPIO_PULLUP_ONLY); // an empty slot must read as silence
    sdmmc_host_t host = SDSPI_HOST_DEFAULT();
    host.slot = SPI2_HOST;
    sdspi_device_config_t slot = SDSPI_DEVICE_CONFIG_DEFAULT();
    slot.host_id = SPI2_HOST;
    slot.gpio_cs = cs;
    esp_vfs_fat_mount_config_t config = {};
    config.format_if_mount_failed = false;
    config.max_files = 2;
    sdmmc_card_t* card = nullptr;
    const esp_err_t error = esp_vfs_fat_sdspi_mount("/sd", &host, &slot, &config, &card);
    if (error == ESP_OK) return;
    std::printf("(no microSD card: %s)\n", esp_err_to_name(error));
    // The driver has released the pin: keep a card that did not start away from the traffic of the screen.
    gpio_set_direction(cs, GPIO_MODE_OUTPUT);
    gpio_set_level(cs, 1);
}

uint32_t open() {
    file = ::open("/sd/WORDS.DIC", O_RDONLY);
    return size_of(file);
}

bool read(uint32_t offset, uint8_t* out, size_t size) {
    return pread(file, out, size, static_cast<off_t>(offset)) == static_cast<ssize_t>(size);
}

bool history_open(const char* name, uint32_t& size) {
    history_close();
    history_path = std::string("/sd/") + name;
    history = ::open(history_path.c_str(), O_RDWR | O_CREAT, 0600);
    size = size_of(history);
    return history >= 0;
}

bool history_read(uint32_t offset, uint8_t* out, size_t size) {
    // Not pread(): it goes back to the old place every time, and in a large file both ways are long.
    return twice([&] {
        return lseek(history, static_cast<off_t>(offset), SEEK_SET) == static_cast<off_t>(offset) &&
               ::read(history, out, size) == static_cast<ssize_t>(size);
    });
}

bool history_write(uint32_t offset, const uint8_t* data, size_t size) {
    // Not pwrite(): in ESP-IDF 5.4.1 it keeps the lock of the file system when the card is full.
    return twice([&] {
        return lseek(history, static_cast<off_t>(offset), SEEK_SET) == static_cast<off_t>(offset) &&
               ::write(history, data, size) == static_cast<ssize_t>(size) && fsync(history) == 0;
    });
}

void history_remove(const char* name) {
    history_close();
    ::unlink((std::string("/sd/") + name).c_str());
}

} // namespace card
