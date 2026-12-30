// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/hw/arduino/tests/idf_fake.h
 * The few names of ESP-IDF that hw/arduino/start.c and hw/esp-idf/store.c use, for a test
 * on a computer. CMake writes esp_err.h, nvs_flash.h and the others as one line that
 * includes this. start_test.cpp gives the functions. The numbers of the errors are those
 * of ESP-IDF 6.1.
 * @ingroup fw_hw */
#ifndef TPP_TESTS_ARDUINO_IDF_FAKE_H_
#define TPP_TESTS_ARDUINO_IDF_FAKE_H_

#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** The core looks at a new image after its first start. */
#define CONFIG_APP_ROLLBACK_ENABLE 1
/** An error of ESP-IDF. */
typedef int esp_err_t;
/** No error. */
#define ESP_OK 0
/** The partition is read-only. */
#define ESP_ERR_NOT_ALLOWED 0x10D
/** The store has no free page. */
#define ESP_ERR_NVS_NO_FREE_PAGES 0x110D
/** The store was written by a newer NVS. */
#define ESP_ERR_NVS_NEW_VERSION_FOUND 0x1110

/** An entry of the partition table, with the one field that matters. */
typedef struct {
    bool readonly; /**< Nothing writes or erases it. */
} esp_partition_t;
/** The type of a partition. */
typedef enum {
    ESP_PARTITION_TYPE_DATA = 1
} esp_partition_type_t;
/** What a data partition holds. */
typedef enum {
    ESP_PARTITION_SUBTYPE_DATA_NVS = 2
} esp_partition_subtype_t;

/** Opens the store. */
esp_err_t nvs_flash_init(void);
/** The first partition of this kind, or NULL. */
const esp_partition_t *esp_partition_find_first(esp_partition_type_t type,
                                                esp_partition_subtype_t subtype,
                                                const char *label);
/** Sets what writes a character of a channel of the ROM; NULL closes it. */
void esp_rom_install_channel_putc(int channel, void (*putc)(char c));
/** Prints through the channels of the ROM. */
int esp_rom_vprintf(const char *format, va_list args);
/** A function like vprintf. */
typedef int (*vprintf_like_t)(const char *, va_list);
/** Sets what prints the messages of ESP-IDF; returns the one before. */
vprintf_like_t esp_log_set_vprintf(vprintf_like_t func);

/** Any other error. */
#define ESP_FAIL (-1)
/** There is no such partition. */
#define ESP_ERR_NOT_FOUND 0x105
/** The key has no value. */
#define ESP_ERR_NVS_NOT_FOUND 0x1102
/** The store has no room. */
#define ESP_ERR_NVS_NOT_ENOUGH_SPACE 0x1105
/** The buffer is too small. */
#define ESP_ERR_NVS_INVALID_LENGTH 0x110C
/** The value is too long. */
#define ESP_ERR_NVS_VALUE_TOO_LONG 0x110E
/** An open namespace. */
typedef uint32_t nvs_handle_t;
/** How a namespace is opened. */
typedef enum {
    NVS_READONLY,
    NVS_READWRITE
} nvs_open_mode_t;
/** How full the store is, with the fields that store.c reads. */
typedef struct {
    size_t available_entries; /**< Entries that can be written. */
    size_t total_entries;     /**< All entries. */
} nvs_stats_t;

/** Opens a namespace. */
esp_err_t nvs_open(const char *name, nvs_open_mode_t mode, nvs_handle_t *handle);
/** Closes it. */
void nvs_close(nvs_handle_t handle);
/** Reads a value. */
esp_err_t nvs_get_blob(nvs_handle_t handle, const char *key, void *out, size_t *length);
/** Writes a value. */
esp_err_t nvs_set_blob(nvs_handle_t handle, const char *key, const void *value,
                       size_t length);
/** Erases a value. */
esp_err_t nvs_erase_key(nvs_handle_t handle, const char *key);
/** Makes the changes last. */
esp_err_t nvs_commit(nvs_handle_t handle);
/** The type of an entry. */
typedef enum {
    NVS_TYPE_BLOB = 0x42
} nvs_type_t;
/** A place in the list of the entries. */
typedef struct nvs_opaque_iterator_t *nvs_iterator_t;
/** What the list says of an entry, with the field that store.c reads. */
typedef struct {
    char key[16]; /**< Its name. */
} nvs_entry_info_t;
/** The first entry of this type. */
esp_err_t nvs_entry_find_in_handle(nvs_handle_t handle, nvs_type_t type,
                                   nvs_iterator_t *it);
/** The next one. */
esp_err_t nvs_entry_next(nvs_iterator_t *it);
/** What it is. */
esp_err_t nvs_entry_info(const nvs_iterator_t it, nvs_entry_info_t *info);
/** Ends the list. */
void nvs_release_iterator(nvs_iterator_t it);
/** Says how full the store is. */
esp_err_t nvs_get_stats(const char *part, nvs_stats_t *stats);

#ifdef __cplusplus
}
#endif

#endif /* TPP_TESTS_ARDUINO_IDF_FAKE_H_ */
