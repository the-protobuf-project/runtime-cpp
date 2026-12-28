/**
 * @file idf_fake.h
 * The few names of ESP-IDF that hw/arduino/start.c uses, for a test on a computer. CMake writes esp_err.h, nvs_flash.h and the others as one line that includes this.
 * start_test.cpp gives the functions. The numbers of the errors are those of ESP-IDF 6.1.
 */
#ifndef TPP_TESTS_ARDUINO_IDF_FAKE_H_
#define TPP_TESTS_ARDUINO_IDF_FAKE_H_

#include <stdarg.h>
#include <stdbool.h>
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
typedef enum { ESP_PARTITION_TYPE_DATA = 1 } esp_partition_type_t;
/** What a data partition holds. */
typedef enum { ESP_PARTITION_SUBTYPE_DATA_NVS = 2 } esp_partition_subtype_t;

/** Opens the store. */
esp_err_t nvs_flash_init(void);
/** The first partition of this kind, or NULL. */
const esp_partition_t *esp_partition_find_first(esp_partition_type_t type, esp_partition_subtype_t subtype, const char *label);
/** Sets what writes a character of a channel of the ROM; NULL closes it. */
void esp_rom_install_channel_putc(int channel, void (*putc)(char c));
/** Prints through the channels of the ROM. */
int esp_rom_vprintf(const char *format, va_list args);
/** A function like vprintf. */
typedef int (*vprintf_like_t)(const char *, va_list);
/** Sets what prints the messages of ESP-IDF; returns the one before. */
vprintf_like_t esp_log_set_vprintf(vprintf_like_t func);

#ifdef __cplusplus
}
#endif

#endif /* TPP_TESTS_ARDUINO_IDF_FAKE_H_ */
