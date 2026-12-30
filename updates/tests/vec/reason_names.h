// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/tests/vec/reason_names.h The names of tpp_updates_reason as the vector
 * files write them (the enum value without its prefix). Not shipped.
 * @ingroup updates_tests */
#ifndef TPP_UPDATES_TESTS_REASON_NAMES_H_
#define TPP_UPDATES_TESTS_REASON_NAMES_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** The name of a reason ("ACCEPTED" for 0), or "?" for a number that has none. */
const char *reason_name(uint32_t reason);

#ifdef __cplusplus
}
#endif

#endif /* TPP_UPDATES_TESTS_REASON_NAMES_H_ */
