// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/adaptors/esp-idf/esp_map.h
 * Inside the ESP-IDF adaptor: the numbers of codes.h for the esp_err_t of the calls. A
 * vendor code never leaves the adaptor (platform.h).
 * @ingroup updates_adaptors */
#ifndef TPP_UPDATES_ESP_MAP_H_
#define TPP_UPDATES_ESP_MAP_H_

#include "esp_err.h"
#include "esp_ota_ops.h"
#include "tpp/updates/codes.h"

/** The result of a call of ESP-IDF as a result of the core. @param err the esp_err_t
 * @return the result of the core (IO for a code with no match) */
static inline int32_t tpp_updates_esp_map(esp_err_t err) {
    switch (err) {
        case ESP_OK:
            return TPP_UPDATES_OK;
        case ESP_ERR_INVALID_ARG:
            return TPP_UPDATES_E_INVALID_ARGUMENT;
        case ESP_ERR_NOT_FOUND:
            return TPP_UPDATES_E_NOT_FOUND;
        case ESP_ERR_NO_MEM:
            return TPP_UPDATES_E_NO_SPACE;
        case ESP_ERR_OTA_VALIDATE_FAILED:
            return TPP_UPDATES_E_REJECTED;
        case ESP_ERR_OTA_ROLLBACK_INVALID_STATE:
        case ESP_ERR_OTA_ROLLBACK_FAILED:
        case ESP_ERR_OTA_PARTITION_CONFLICT:
        case ESP_ERR_OTA_ALREADY_IN_PROGRESS:
            return TPP_UPDATES_E_BAD_STATE;
        default:
            return TPP_UPDATES_E_IO;
    }
}

#endif /* TPP_UPDATES_ESP_MAP_H_ */
