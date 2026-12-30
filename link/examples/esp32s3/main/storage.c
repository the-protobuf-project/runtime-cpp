// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/examples/esp32s3/main/storage.c The non-volatile storage of the example
 * (storage.h): the one place that starts NVS, for Bluetooth, for Wi-Fi and for no radio
 * at all. @ingroup link_examples */
#include "storage.h"

#include <stdio.h>

#include "nvs_flash.h"

/** Starts NVS, and erases and starts it again when the partition is full or of a newer
 * version; true when it runs. */
bool example_storage_start(void) {
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        err = nvs_flash_erase(); /* the partition holds nothing of ours: the PHY
                                    calibration is made again */
        if (err == ESP_OK) {
            err = nvs_flash_init();
        }
    }
    if (err != ESP_OK) {
        printf("storage: nvs_flash_init failed: %s\n", esp_err_to_name(err));
        return false;
    }
    return true;
}
