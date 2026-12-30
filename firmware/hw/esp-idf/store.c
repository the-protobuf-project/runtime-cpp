// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/hw/esp-idf/store.c
 * tpp/hw_store.h for the ESP32-S3 on NVS, the key-value store of ESP-IDF: partition
 * "nvs", namespace "tpp", the key N as a blob named "kN".
 *
 * What nvs.h and nvs_flash.h of ESP-IDF 6.1 say (read here): nvs_commit must be called
 * after setting a value "to ensure changes are written to non-volatile storage";
 * nvs_flash_init answers ESP_ERR_NVS_NO_FREE_PAGES for a partition with no empty page.
 * What the design took from the documentation of NVS (protos-and-settings.md 8.5): a
 * power loss at any point loses only the pair that was being written. Neither was tried
 * on a board. This file never erases the partition. The usual recovery (nvs_flash_erase)
 * would also take the values of Wi-Fi and Bluetooth, which are not ours: a partition that
 * NVS refuses answers IO, the library goes on with its defaults and counts the failure,
 * and a person erases the partition. NVS keeps its own tables on the heap; the library
 * does not allocate.
 * @ingroup fw_hw */
#include <stddef.h>
#include <stdint.h>

#include "nvs.h"
#include "nvs_flash.h"

#include "internal.h"
#include "store_name.h"
#include "store_room.h"
#include "tpp/hw_store.h"

/** The namespace of the library in the partition "nvs". */
#define TPP_IDF_STORE_NAMESPACE "tpp"

/** The Link code of an NVS error. @param err the error @return the code */
static int32_t map_error(esp_err_t err) {
    switch (err) {
        case ESP_OK:
            return TPP_LINK_OK;
        case ESP_ERR_NVS_NOT_FOUND:
            return TPP_LINK_E_NOT_FOUND;
        case ESP_ERR_NVS_INVALID_LENGTH:
            return TPP_LINK_E_BUFFER_TOO_SMALL;
        case ESP_ERR_NVS_NOT_ENOUGH_SPACE:
            return TPP_LINK_E_WOULD_BLOCK;
        case ESP_ERR_NVS_VALUE_TOO_LONG:
            return TPP_LINK_E_TOO_LARGE;
        case ESP_ERR_NOT_FOUND: /* the partition table has no partition "nvs" */
            return TPP_LINK_E_UNSUPPORTED;
        default:
            return TPP_LINK_E_IO;
    }
}

/** Starts NVS (again and again until it works: a second nvs_flash_init of a good
 * partition does nothing) and opens the namespace. ESP_OK, or why not. @param mode
 * read-only or read-write
 * @param handle receives the handle @return ESP_OK, or why not */
static esp_err_t open_store(nvs_open_mode_t mode, nvs_handle_t *handle) {
    static int ready;
#ifdef TPP_HW_ARDUINO
    if (tpp_hw_arduino_store_refused()) {
        return ESP_FAIL; /* NVS may work by now and miss values: NOT_FOUND would say "no
                            owner" */
    }
#endif
    if (!ready) {
        const esp_err_t err = nvs_flash_init();
        if (err != ESP_OK) {
            return err;
        }
        ready = 1;
    }
    return nvs_open(TPP_IDF_STORE_NAMESPACE, mode, handle);
}

/** tpp_hw_store_get on NVS: nvs_get_blob. A namespace that was never written answers
 * NOT_FOUND, as a missing key does. */
int32_t tpp_hw_store_get(uint32_t key, void *buffer, uint32_t *len) {
    char name[TPP_IDF_STORE_NAME];
    nvs_handle_t handle;
    if (buffer == NULL || len == NULL || !make_name(key, name)) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    esp_err_t err = open_store(NVS_READONLY, &handle);
    if (err != ESP_OK) {
        return map_error(err);
    }
    size_t size = *len;
    err = nvs_get_blob(handle, name, buffer, &size);
    nvs_close(handle);
    if (err == ESP_OK || err == ESP_ERR_NVS_INVALID_LENGTH) {
        *len = (uint32_t)size;
    }
    return map_error(err);
}

/** ESP_OK when an application may write len bytes under name; NOT_ENOUGH_SPACE when that
 * would take the room of the library's values (store_room.h); else why NVS cannot say.
 * @param handle the handle @param name the name of the value @param len its new size
 * @return ESP_OK, ESP_ERR_NVS_NOT_ENOUGH_SPACE, or the error of NVS */
static esp_err_t room_for(nvs_handle_t handle, const char *name, uint32_t len) {
    nvs_stats_t stats;
    size_t old_len = 0;
    esp_err_t err = nvs_get_blob(handle, name, NULL, &old_len);
    if (err != ESP_OK && err != ESP_ERR_NVS_NOT_FOUND) {
        return err;
    }
    if (err == ESP_ERR_NVS_NOT_FOUND) {
        old_len = 0;
    }
    err = nvs_get_stats(NULL, &stats);
    if (err != ESP_OK) {
        return err;
    }
    const int fits =
        tpp_idf_store_room((uint32_t)stats.available_entries,
                           (uint32_t)stats.total_entries, len, (uint32_t)old_len);
    return fits ? ESP_OK : ESP_ERR_NVS_NOT_ENOUGH_SPACE;
}

/** tpp_hw_store_put on NVS: nvs_set_blob, then nvs_commit. A key of an application first
 * asks for room. */
int32_t tpp_hw_store_put(uint32_t key, const void *bytes, uint32_t len) {
    char name[TPP_IDF_STORE_NAME];
    nvs_handle_t handle;
    if (bytes == NULL || len == 0u || !make_name(key, name)) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (len > TPP_HW_STORE_VALUE_MAX) {
        return TPP_LINK_E_TOO_LARGE;
    }
    esp_err_t err = open_store(NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        return map_error(err);
    }
    if (key >= TPP_HW_STORE_APP_KEY) {
        err = room_for(handle, name, len);
    }
    if (err == ESP_OK) {
        err = nvs_set_blob(handle, name, bytes, len);
    }
    if (err == ESP_OK) {
        err = nvs_commit(handle);
    }
    nvs_close(handle);
    return map_error(err);
}

/** tpp_hw_store_erase on NVS: nvs_erase_key, then nvs_commit. A key that has no value is
 * no error. */
int32_t tpp_hw_store_erase(uint32_t key) {
    char name[TPP_IDF_STORE_NAME];
    nvs_handle_t handle;
    if (!make_name(key, name)) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    esp_err_t err = open_store(NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        return map_error(err);
    }
    err = nvs_erase_key(handle, name);
    if (err == ESP_OK) {
        err = nvs_commit(handle);
    }
    nvs_close(handle);
    return err == ESP_ERR_NVS_NOT_FOUND ? TPP_LINK_OK : map_error(err);
}

/** tpp_hw_store_next on NVS, which lists its names in no order (and takes a few bytes of
 * heap for the time of the list). */
int32_t tpp_hw_store_next(uint32_t first, uint32_t last, uint32_t *key) {
    nvs_handle_t handle;
    nvs_iterator_t it = NULL;
    uint32_t best = 0u;
    if (key == NULL || first == 0u || first > last || last > TPP_HW_STORE_KEY_MAX) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    esp_err_t err = open_store(NVS_READONLY, &handle);
    if (err != ESP_OK) {
        return map_error(err);
    }
    for (err = nvs_entry_find_in_handle(handle, NVS_TYPE_BLOB, &it); err == ESP_OK;
         err = nvs_entry_next(&it)) {
        nvs_entry_info_t info;
        const uint32_t found =
            nvs_entry_info(it, &info) == ESP_OK ? read_name(info.key) : 0u;
        best = found >= first && found <= last && (best == 0u || found < best) ? found
                                                                               : best;
    }
    nvs_release_iterator(it);
    nvs_close(handle);
    *key = best != 0u ? best : *key;
    return err == ESP_ERR_NVS_NOT_FOUND && best != 0u ? TPP_LINK_OK : map_error(err);
}
