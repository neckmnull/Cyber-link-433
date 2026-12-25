#include <cassert>
#include <cstring>
#include <iostream>
#include <map>
#include <string>
#include <vector>

#define CONFIG_NVS_SEC_KEY_PROTECT_USING_HMAC 1
using esp_err_t = int;
using nvs_handle_t = std::string;
struct nvs_sec_cfg_t { unsigned char keys[64]; };
constexpr int ESP_OK = 0, ESP_FAIL = 1, ESP_ERR_NVS_NOT_FOUND = 2, ESP_ERR_NVS_SEC_HMAC_KEY_NOT_FOUND = 3;
constexpr int NVS_READONLY = 0, NVS_READWRITE = 1;
constexpr const char* NVS_DEFAULT_PART_NAME = "nvs";

static std::map<std::string, std::vector<uint8_t>> flash;
static bool key = false, secure = false, busy = false, fail_commit = false;
static unsigned erasures = 0;
static int scheme;
int* nvs_flash_get_default_security_scheme() { return &scheme; }
int nvs_flash_read_security_cfg_v2(int*, nvs_sec_cfg_t*) {
    return key ? ESP_OK : ESP_ERR_NVS_SEC_HMAC_KEY_NOT_FOUND;
}
int nvs_flash_generate_keys_v2(int*, nvs_sec_cfg_t*) {
    if (busy) return ESP_FAIL;
    key = true;
    return ESP_OK;
}
int nvs_flash_init_partition(const char*) { assert(!key); secure = false; return ESP_OK; }
int nvs_flash_init() { assert(key); secure = true; return ESP_OK; }
int nvs_flash_deinit() { return ESP_OK; }
int nvs_flash_erase() { ++erasures; flash.clear(); return ESP_OK; }
int nvs_open(const char* name, int mode, nvs_handle_t* h) {
    assert(mode == NVS_READONLY || secure);
    *h = name;
    return ESP_OK;
}
int nvs_get_blob(nvs_handle_t h, const char* k, void* data, size_t* size) {
    const auto it = flash.find(h + k);
    if (it == flash.end()) return ESP_ERR_NVS_NOT_FOUND;
    if (data && *size < it->second.size()) return ESP_FAIL;
    *size = it->second.size();
    if (data) std::memcpy(data, it->second.data(), *size);
    return ESP_OK;
}
int nvs_set_blob(nvs_handle_t h, const char* k, const uint8_t* data, size_t n) {
    assert(secure);
    flash[h + k] = {data, data + n};
    return ESP_OK;
}
void nvs_close(nvs_handle_t) {}
int nvs_commit(nvs_handle_t) { return fail_commit ? ESP_FAIL : ESP_OK; }

#include "group.h"
#include "storage_init.h"

void test_first_hmac_boot() {
    flash = {{"sm_vaultblob", {1, 2}}, {"sm_peerkey", {3}}, {"sm_netcfg", {4}}, {"sm_vaultbridge", {5}},
             {"sm_groupkeys", std::vector<uint8_t>(4 + sizeof(chat::Group::Keys) + 16, 6)}};
    const auto before = flash;
    busy = true;
    assert(storage::init() == ESP_FAIL && !erasures && flash == before);
    busy = false;
    assert(storage::init() == ESP_OK && secure && erasures == 1 && flash == before);
    assert(storage::init() == ESP_OK && erasures == 1 && flash == before);
    assert(storage::erase_and_init() == ESP_OK && key && secure && flash.empty());
    key = false;
    assert(storage::init() == ESP_OK && key && secure && flash.empty());
    key = false;
    flash = before;
    fail_commit = true;
    assert(storage::init() == ESP_FAIL);
}

int main() {
    test_first_hmac_boot();
    std::cout << "NVS first HMAC boot, restore, re-open, erase and error handling (mock): PASS\n";
}
