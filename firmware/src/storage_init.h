#pragma once

#include <vector>
#include "security_core.h"
#ifdef ESP_PLATFORM
#include "nvs_flash.h"
#if CONFIG_NVS_SEC_KEY_PROTECT_USING_HMAC
#include "nvs_sec_provider.h"
#endif
#endif

namespace storage {

inline esp_err_t erase_and_init() {
    const auto erased = nvs_flash_erase();
    return erased == ESP_OK ? nvs_flash_init() : erased;
}

#if CONFIG_NVS_SEC_KEY_PROTECT_USING_HMAC
// On a first HMAC boot, mounting the old entries as ciphertext would invalidate
// them. Read the application blobs before provisioning the key. Keep power
// connected through the erase and restore: the temporary copy is in RAM.
struct SavedBlob {
    const char* space;
    const char* key;
    std::vector<uint8_t> data{};
    ~SavedBlob() { security::secure_zero(data.data(), data.size()); }

    esp_err_t load() {
        nvs_handle_t h;
        auto err = nvs_open(space, NVS_READONLY, &h);
        if (err == ESP_ERR_NVS_NOT_FOUND) return ESP_OK;
        if (err != ESP_OK) return err;
        size_t n = 0;
        err = nvs_get_blob(h, key, nullptr, &n);
        if (err == ESP_OK) {
            data.resize(n);
            err = nvs_get_blob(h, key, data.data(), &n);
        }
        nvs_close(h);
        return err == ESP_ERR_NVS_NOT_FOUND ? ESP_OK : err;
    }
    esp_err_t restore() const {
        if (data.empty()) return ESP_OK;
        nvs_handle_t h;
        auto err = nvs_open(space, NVS_READWRITE, &h);
        if (err != ESP_OK) return err;
        err = nvs_set_blob(h, key, data.data(), data.size());
        if (err == ESP_OK) err = nvs_commit(h);
        nvs_close(h);
        if (err != ESP_OK) return err;
        SavedBlob check{space, key};
        err = check.load();
        if (err != ESP_OK) return err;
        return check.data == data ? ESP_OK : ESP_FAIL;
    }
};

inline esp_err_t init() {
    auto* scheme = nvs_flash_get_default_security_scheme();
    nvs_sec_cfg_t cfg{};
    auto err = nvs_flash_read_security_cfg_v2(scheme, &cfg);
    security::secure_zero(&cfg, sizeof(cfg));
    if (err == ESP_OK) return nvs_flash_init();
    if (err != ESP_ERR_NVS_SEC_HMAC_KEY_NOT_FOUND) return err;

    SavedBlob blobs[] = {{"sm_vault", "blob"}, {"sm_net", "cfg"}, {"sm_peer", "key"}, {"sm_vault", "bridge"},
                         {"sm_vault", "latch"}, {"sm_net", "more"}, {"sm_group", "keys"}, {"sm_group", "count"}, {"sm_group", "left"}, {"sm_sess", "mark"}, {"sm_net", "name"}};
    err = nvs_flash_init_partition(NVS_DEFAULT_PART_NAME);
    if (err != ESP_OK) return err;
    for (auto& blob : blobs) {
        err = blob.load();
        if (err != ESP_OK) break;
    }
    const auto closed = nvs_flash_deinit();
    if (err != ESP_OK) return err;
    if (closed != ESP_OK) return closed;
    // Never erase on an occupied eFuse block, read error or key derivation failure.
    err = nvs_flash_generate_keys_v2(scheme, &cfg);
    security::secure_zero(&cfg, sizeof(cfg));
    if (err != ESP_OK) return err;
    err = erase_and_init();
    if (err != ESP_OK) return err;
    for (const auto& blob : blobs) {
        err = blob.restore();
        if (err != ESP_OK) return err;
    }
    return ESP_OK;
}
#else
inline esp_err_t init() {
    auto err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) return erase_and_init();
    return err;
}
#endif

} // namespace storage
