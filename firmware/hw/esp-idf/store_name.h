// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/hw/esp-idf/store_name.h
 * The names of the store on NVS: key N is the name "kN" (1 to TPP_HW_STORE_KEY_MAX, no
 * leading zero), written and read back. Static, for store.c alone, and free of NVS, so a
 * host test can include it.
 * @ingroup fw_hw */
#ifndef TPP_FIRMWARE_HW_ESP_IDF_STORE_NAME_H_
#define TPP_FIRMWARE_HW_ESP_IDF_STORE_NAME_H_

#include <stddef.h>
#include <stdint.h>

#include "tpp/hw_store.h"

/** Room for "k", five digits and the end. */
#define TPP_IDF_STORE_NAME 7u

/** Writes "kN" for key into name; 0 when key is not 1 to TPP_HW_STORE_KEY_MAX. @param key
 * the key @param name receives the name @return 1, or 0 */
static int make_name(uint32_t key, char name[TPP_IDF_STORE_NAME]) {
    if (key == 0u || key > TPP_HW_STORE_KEY_MAX) {
        return 0;
    }
    uint32_t scale = 10000u;
    size_t at = 0;
    name[at++] = 'k';
    while (scale > key) {
        scale /= 10u;
    }
    for (; scale != 0u; scale /= 10u) {
        name[at++] = (char)('0' + (int)((key / scale) % 10u));
    }
    name[at] = '\0';
    return 1;
}

/** The number N of a name "kN"; 0 for any other name. @param name the name @return N, or
 * 0 */
static uint32_t read_name(const char *name) {
    uint32_t key = 0u;
    size_t at = 1u;
    for (; name[0] == 'k' && name[at] >= '0' && name[at] <= '9' &&
           key <= TPP_HW_STORE_KEY_MAX;
         ++at) {
        key = key * 10u + (uint32_t)(name[at] - '0');
    }
    return name[0] == 'k' && name[at] == '\0' ? key : 0u;
}

#endif /* TPP_FIRMWARE_HW_ESP_IDF_STORE_NAME_H_ */
