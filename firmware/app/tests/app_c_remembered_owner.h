// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/app/tests/app_c_remembered_owner.h The C half of remembered_test: code
 * as an owner writes it in C11 that remembers a number and a text. @ingroup fw_app */
#ifndef TPP_FIRMWARE_TESTS_APP_C_REMEMBERED_OWNER_H_
#define TPP_FIRMWARE_TESTS_APP_C_REMEMBERED_OWNER_H_

#include "tpp/firmware/settings/remembered.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The fields, as a generator would write them. */
typedef struct keeper {
    tpp_fw_remembered speed; /**< A number. */
    tpp_fw_remembered label; /**< A text of at most 8 bytes. */
} keeper;

/** Remembers both; 0 or the first error. */
int32_t keeper_keep(const keeper *k, int32_t speed, const char *label);
/** The speed that is remembered, or -1. */
int32_t keeper_speed(const keeper *k);

#ifdef __cplusplus
}
#endif

#endif /* TPP_FIRMWARE_TESTS_APP_C_REMEMBERED_OWNER_H_ */
