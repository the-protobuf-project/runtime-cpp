// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/app/tests/app_c_owner.h The C half of app_c_test: code as an owner
 * writes it in C11, called from the C++ test. @ingroup fw_app */
#ifndef TPP_FIRMWARE_TESTS_APP_C_OWNER_H_
#define TPP_FIRMWARE_TESTS_APP_C_OWNER_H_

#include "tpp/firmware/app/app.h"

#ifdef __cplusplus
extern "C" {
#endif

/** What the C code saw. */
typedef struct owner {
    tpp_fw_led led;        /**< The LED it blinks. */
    tpp_fw_runner *runner; /**< The runner. */
    uint64_t last_ms;      /**< The time of the last alarm. */
    uint32_t alarms;       /**< Alarms that ran. */
    uint32_t what;         /**< The last record. */
    uint32_t value;        /**< Its number. */
} owner;

/** Starts an alarm that turns the LED over every period_ms, and takes the records. The id
 * goes to *id. */
int32_t owner_start(owner *o, uint64_t period_ms, uint32_t *id);

#ifdef __cplusplus
}
#endif

#endif /* TPP_FIRMWARE_TESTS_APP_C_OWNER_H_ */
