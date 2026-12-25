#include "card.h"

#include <algorithm>
#include <cstdio>
#include <initializer_list>
#include <memory>
#include <new>
#include <string>

#include <dirent.h>
#include <fcntl.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#include "driver/sdspi_host.h"
#include "esp_log.h"
#include "esp_vfs_fat.h"
#include "sdmmc_cmd.h"
#include "wear_levelling.h"

#include "hardware_profile_c6.h"

namespace card {
namespace {

constexpr gpio_num_t cs = static_cast<gpio_num_t>(RED_SD_CS_GPIO);
int file = -1, app = -1;

uint32_t size_of(int opened) {
    struct stat info = {};
    return opened >= 0 && fstat(opened, &info) == 0 && info.st_size >= 0 && info.st_size <= 0x7FFFFFFF ? static_cast<uint32_t>(info.st_size) : 0;
}

constexpr const char* in_card = "/sd";
constexpr const char* in_flash = "/talk";
const char* root = nullptr; // where the talk goes
bool flash_ready = false, card_refuses = false;
char talk[9] = {};

struct Opened {
    int fd = -1;
    uint32_t file = 0;
} present, earlier, spare; // the file for new entries, an older one that is being read, one in the flash while the card has the talk

std::string path_of(const char* where, const char* name, uint32_t number) {
    char path[32];
    std::snprintf(path, sizeof(path), "%s/%s.%03u", where, name, static_cast<unsigned>(number));
    return path;
}

void close_one(Opened& one) {
    if (one.fd >= 0) ::close(one.fd);
    one.fd = -1;
}

void history_close() {
    close_one(present);
    close_one(earlier);
    close_one(spare);
}

// After one error FatFs refuses this file for good, so it is opened again and gets a second chance.
template <class Action>
bool twice(uint32_t number, Action action) {
    if (!root || !talk[0]) return false;
    Opened& one = present.fd >= 0 && present.file == number ? present : earlier;
    if (&one == &earlier && earlier.file != number) close_one(earlier);
    for (int again = 0; again < 2; ++again) {
        if (one.fd < 0) one = {::open(path_of(root, talk, number).c_str(), O_RDWR), number};
        if (one.fd >= 0 && action(one.fd)) return true;
        close_one(one);
        one.file = number;
    }
    return false;
}

bool find(const char* where, const char* name, uint32_t& oldest, uint32_t& newest) {
    DIR* dir = opendir(where);
    if (!dir) return false;
    bool any = false;
    while (const dirent* entry = readdir(dir)) {
        unsigned number = 0;
        if (strncasecmp(entry->d_name, name, 8) != 0 || std::sscanf(entry->d_name + 8, ".%3u", &number) != 1) continue;
        oldest = any ? std::min<uint32_t>(oldest, number) : number;
        newest = any ? std::max<uint32_t>(newest, number) : number;
        any = true;
    }
    closedir(dir);
    return any;
}

// A full or write-protected card still gives the dictionaries and the app, but the talk needs another place.
bool can_write() {
    constexpr const char* path = "/sd/CHECK.TMP";
    const int fd = ::open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    const uint8_t byte = 0;
    const bool good = fd >= 0 && ::write(fd, &byte, 1) == 1 && fsync(fd) == 0;
    if (fd >= 0) ::close(fd);
    ::unlink(path);
    return good;
}

void mount_flash() {
    esp_vfs_fat_mount_config_t config = {};
    config.format_if_mount_failed = true;
    config.max_files = 3;
    config.allocation_unit_size = 4096;
    config.use_one_fat = true;
    wl_handle_t handle = WL_INVALID_HANDLE;
    const esp_err_t error = esp_vfs_fat_spiflash_mount_rw_wl(in_flash, "talk", &config, &handle);
    flash_ready = error == ESP_OK;
    if (!flash_ready) std::printf("(no place for the talk in the flash: %s)\n", esp_err_to_name(error));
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
    config.max_files = 4;
    sdmmc_card_t* card = nullptr;
    const esp_err_t error = esp_vfs_fat_sdspi_mount("/sd", &host, &slot, &config, &card);
    if (error == ESP_OK) {
        mount_flash(); // what was kept without a card may have to move
        card_refuses = !can_write();
        root = card_refuses && flash_ready ? in_flash : in_card;
        return;
    }
    std::printf("(no microSD card: %s)\n", esp_err_to_name(error));
    // The driver has released the pin: keep a card that did not start away from the traffic of the screen.
    gpio_set_direction(cs, GPIO_MODE_OUTPUT);
    gpio_set_level(cs, 1);
    mount_flash();
    if (flash_ready) root = in_flash;
}

uint32_t open() {
    file = ::open("/sd/WORDS.DIC", O_RDONLY);
    return size_of(file);
}

bool read(uint32_t offset, uint8_t* out, size_t size) {
    return pread(file, out, size, static_cast<off_t>(offset)) == static_cast<ssize_t>(size);
}

bool history_files(const char* name, uint32_t& oldest, uint32_t& newest) {
    history_close();
    std::snprintf(talk, sizeof(talk), "%s", name);
    oldest = newest = 0;
    if (!root) return false;
    find(root, talk, oldest, newest);
    return true;
}

bool history_open(const char* name, uint32_t number, uint32_t& size) {
    history_close();
    std::snprintf(talk, sizeof(talk), "%s", name);
    if (!root) return false;
    if (root == in_flash && number >= 2) ::unlink(path_of(root, talk, number - 2).c_str());
    present = {::open(path_of(root, talk, number).c_str(), O_RDWR | O_CREAT, 0600), number};
    size = size_of(present.fd);
    return present.fd >= 0;
}

bool history_read(uint32_t number, uint32_t offset, uint8_t* out, size_t size) {
    // Not pread(): it goes back to the old place every time, and in a large file both ways are long.
    return twice(number, [&](int fd) {
        return lseek(fd, static_cast<off_t>(offset), SEEK_SET) == static_cast<off_t>(offset) && ::read(fd, out, size) == static_cast<ssize_t>(size);
    });
}

bool history_write(uint32_t number, uint32_t offset, const uint8_t* data, size_t size) {
    // Not pwrite(): in ESP-IDF 5.4.1 it keeps the lock of the file system when the card is full.
    return twice(number, [&](int fd) {
        return lseek(fd, static_cast<off_t>(offset), SEEK_SET) == static_cast<off_t>(offset) &&
               ::write(fd, data, size) == static_cast<ssize_t>(size) && fsync(fd) == 0;
    });
}

bool history_on_card() { return root == in_card; }

bool history_to_flash() {
    if (root != in_card || !flash_ready) return false;
    history_close();
    card_refuses = true;
    root = in_flash;
    return true;
}

bool refuses() { return card_refuses; }

bool spare_files(uint32_t& oldest, uint32_t& newest) {
    return root == in_card && flash_ready && find(in_flash, talk, oldest, newest);
}

bool spare_read(uint32_t number, uint32_t offset, uint8_t* out, size_t size) {
    if (spare.fd < 0 || spare.file != number) {
        close_one(spare);
        spare = {::open(path_of(in_flash, talk, number).c_str(), O_RDONLY), number};
    }
    return lseek(spare.fd, static_cast<off_t>(offset), SEEK_SET) == static_cast<off_t>(offset) &&
           ::read(spare.fd, out, size) == static_cast<ssize_t>(size);
}

void spare_remove() {
    uint32_t oldest = 0, newest = 0;
    close_one(spare);
    if (!spare_files(oldest, newest)) return;
    for (uint32_t k = oldest; k <= newest; ++k) ::unlink(path_of(in_flash, talk, k).c_str());
}

void history_remove(const char* name) {
    history_close();
    for (const char* where : {in_card, in_flash}) {
        uint32_t oldest = 0, newest = 0;
        if ((where == in_card ? root != in_card && !card_refuses : !flash_ready) || !find(where, name, oldest, newest)) continue;
        for (uint32_t k = oldest; k <= newest; ++k) ::unlink(path_of(where, name, k).c_str());
    }
}

uint32_t app_open() {
    app = ::open("/sd/CYBERLNK.APK", O_RDONLY);
    return size_of(app);
}

bool app_read(uint8_t* out, size_t size) {
    return ::read(app, out, size) == static_cast<ssize_t>(size);
}

void app_close() {
    if (app >= 0) ::close(app);
    app = -1;
}

} // namespace card
