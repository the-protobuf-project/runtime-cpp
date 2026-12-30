// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file updates/adaptors/esp-idf/tpp_updates_esp.h
 * The platform of the updates capability on ESP-IDF 6 (ESP32-S3): the boot, slot, store and clock tables of the core over esp_ota_*, esp_partition_* and NVS, and the
 * incremental SHA-256 over PSA. NOT RUN: this code never ran on a board. It was written from the headers of ESP-IDF 6.1.0 and from app_update/esp_ota_ops.c as they are
 * on the machine that wrote it; README.md has the table of the call behind each function and says what a syntax check covered.
 *
 * A trial boot needs CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE in the sdkconfig of the BOOTLOADER (default n). The adaptor reads it from the sdkconfig of the
 * application, which is right only when the bootloader was built from the same one. Until that option is known to be on, build with TPP_UPDATES_ESP_TRIAL=0 (the default
 * when the option is off): the boot table then reports no trial boot and the device refuses every offer.
 *
 * The signature check is the application's: fill verify, equal and sig_algs of the crypto table yourself, and call tpp_updates_esp_sha256 for the four SHA-256 members. No
 * key is created or stored here, and no test key may be in a product's key table (keys.h, check_keys.sh).
 * @ingroup updates_adaptors */
#ifndef TPP_UPDATES_ESP_H_
#define TPP_UPDATES_ESP_H_

#include <stdint.h>

#include "esp_ota_ops.h"
#include "esp_partition.h"
#include "nvs.h"
#include "tpp/updates/app.h"
#include "tpp/updates/crypto.h"
#include "tpp/updates/platform.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The state of the adaptor, in the caller's storage; it must outlive the tables that point to it. One per device. */
typedef struct tpp_updates_esp {
    const esp_partition_t *target;  /**< the partition that receives the image: esp_ota_get_next_update_partition(NULL) */
    nvs_handle_t nvs;               /**< the NVS namespace of the journal, the history and the manifest */
    esp_ota_handle_t handle;        /**< the handle of the open esp_ota_begin or esp_ota_resume, valid while open is 1 */
    uint32_t written;               /**< bytes of the image that were given to esp_ota_write, counted from the start of the image */
    uint32_t newest[2];             /**< the sequence number of the newest cell of the journal and of the history, 0 when empty */
    uint8_t open;                   /**< 1 while a write handle is open */
    uint8_t scanned[2];             /**< 1 once newest[] was read from NVS */
} tpp_updates_esp;

/** Opens the adaptor: finds the target partition and opens the NVS namespace nvs_namespace (nvs_flash_init is the application's). @param e the adaptor @param nvs_namespace the NVS namespace @return OK, NOT_FOUND (no second app partition) or IO */
int32_t tpp_updates_esp_open(tpp_updates_esp *e, const char *nvs_namespace);
/** Fills the boot table (info, mark_trial, confirm, request_rollback, cancel_trial, reboot) over e. @param e the adaptor @param out the table */
void tpp_updates_esp_boot(tpp_updates_esp *e, tpp_updates_boot_ops *out);
/** Fills the slot table over e (esp_ota_begin or esp_ota_resume, esp_ota_write, esp_ota_end); the slot can resume. @param e the adaptor @param out the table */
void tpp_updates_esp_slot(tpp_updates_esp *e, tpp_updates_slot_ops *out);
/** Fills the store table over e: rings of cells in NVS blobs, one blob for the manifest. @param e the adaptor @param out the table */
void tpp_updates_esp_store(tpp_updates_esp *e, tpp_updates_store_ops *out);
/** Fills the clock table: esp_timer_get_time in milliseconds. @param out the table */
void tpp_updates_esp_clock(tpp_updates_clock_ops *out);
/** Sets the four SHA-256 members of out (and user and the sizes) over PSA Crypto; verify, equal and sig_algs stay the application's. psa_crypto_init is the application's. @param out the crypto table */
void tpp_updates_esp_sha256(tpp_updates_crypto_ops *out);

#ifdef __cplusplus
}
#endif

#endif /* TPP_UPDATES_ESP_H_ */
