// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/security/counter_hook.c counter_hook.c: the test-only hook of the
 * send counter (counter_hook.h). @ingroup link_tests */
#include "counter_hook.h"

#include <stddef.h>

#include "tpp/link/core/state.h"

#if TPP_LINK_SECURITY
#include "tpp/link/security/sec.h"
#endif

/** Sets the send counter of l; TPP_LINK_E_BAD_STATE when it holds no send key, else
 * TPP_LINK_OK. */
int32_t tpp_link_sec_test_counter(tpp_link *l, uint32_t counter) {
#if TPP_LINK_SECURITY
    if (l == NULL || !tpp_link_sec_keyed(l)) {
        return TPP_LINK_E_BAD_STATE;
    }
    l->sec.send_ctr = counter;
    return TPP_LINK_OK;
#else
    (void)l;
    (void)counter;
    return TPP_LINK_E_UNSUPPORTED;
#endif
}
