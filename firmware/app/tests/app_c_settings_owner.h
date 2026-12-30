// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/app/tests/app_c_settings_owner.h The C half of app_c_settings_test:
 * code as an owner writes it in C11 that reads settings of every type. @ingroup fw_app */
#ifndef TPP_FIRMWARE_TESTS_APP_C_SETTINGS_OWNER_H_
#define TPP_FIRMWARE_TESTS_APP_C_SETTINGS_OWNER_H_

#include "tpp/firmware/app/app.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The settings, as a generator would write them, and what the C code read. */
typedef struct reader {
    tpp_fw_number_setting level; /**< A signed number. */
    tpp_fw_number_setting limit; /**< An unsigned number. */
    tpp_fw_flag_setting on;      /**< A flag. */
    tpp_fw_bytes_setting key;    /**< Bytes. */
    int64_t sum;                 /**< The limit and the level, or 0 when it is off. */
    uint32_t key_sum;            /**< The bytes of the key added up. */
} reader;

/** Reads all of them again. */
void reader_read(reader *r);

#ifdef __cplusplus
}
#endif

#endif /* TPP_FIRMWARE_TESTS_APP_C_SETTINGS_OWNER_H_ */
