// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/hw/esp-idf/identity.c
 * tpp_hw_device_id on the ESP32-S3: the base MAC address that Espressif wrote into the
 * eFuses at the factory, read with esp_efuse_mac_get_default. It reads the eFuses and
 * never writes them; a custom MAC set by an application does not change it.
 * @ingroup fw_hw */
#include <string.h>

#include "esp_mac.h"
#include "tpp/hw_identity.h"
#include "tpp/link/codes.h"

int32_t tpp_hw_device_id(uint8_t out[TPP_HW_DEVICE_ID_SIZE]) {
    memset(out, 0, TPP_HW_DEVICE_ID_SIZE);
    uint8_t mac[6] = {0};
    if (esp_efuse_mac_get_default(mac) != ESP_OK) {
        return TPP_LINK_E_IO;
    }
    memcpy(out, mac, sizeof mac);
    return TPP_LINK_OK;
}
