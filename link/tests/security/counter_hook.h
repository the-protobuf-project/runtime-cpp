// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/security/counter_hook.h
 * A test-only hook of the core built with --//link:security=true: it sets the counter of
 * the next SEALED packet that the link sends, for the vector step send_counter
 * (docs/vectors.md "Protected sessions"). It is compiled into tests only; the product
 * library has no such function.
 * @ingroup link_tests */
#ifndef TPP_LINK_TESTS_SECURITY_COUNTER_HOOK_H_
#define TPP_LINK_TESTS_SECURITY_COUNTER_HOOK_H_

#include <stdint.h>

#include "tpp/link.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Sets the send counter of l; returns TPP_LINK_E_BAD_STATE when the link holds no send
 * key (the hook is legal only while keyed), else TPP_LINK_OK. */
int32_t tpp_link_sec_test_counter(tpp_link *l, uint32_t counter);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_TESTS_SECURITY_COUNTER_HOOK_H_ */
