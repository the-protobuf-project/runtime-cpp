// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/include/tpp/link/core/state_size.h
 * The sizes of the state of state.h: the bytes of its arrays and of the whole block for a
 * set of limits, the state budget of spec.md section 13, and the checks on 32-bit targets
 * that each part keeps its size and the defaults stay inside the budget. It includes
 * state.h; a file that needs the sizes includes this header.
 * @ingroup link_abi */
#ifndef TPP_LINK_CORE_STATE_SIZE_H_
#define TPP_LINK_CORE_STATE_SIZE_H_

#include <stdint.h>

#include "tpp/link/core/state.h"

/** Rounds a part size up to the pointer size, so that every part starts aligned. */
#define TPP_LINK_PART(n) \
    (((uint32_t)(n) + (uint32_t)sizeof(void *) - 1u) & ~((uint32_t)sizeof(void *) - 1u))

/** Bytes of n elements of type T. */
#define TPP_LINK_ARR(n, T) ((uint32_t)(n) * (uint32_t)sizeof(T))

/** Bytes of the arrays for channels CH, reassembly slots RX, transmit slots TX and calls
 * CALLS (each slot array has one more for channel 0); each array is rounded up to the
 * pointer size. */
// clang-format off
#define TPP_LINK_ARRAYS_BYTES(CH, RX, TX, CALLS) (TPP_LINK_PART(TPP_LINK_ARR(CH, tpp_link_channel)) + TPP_LINK_PART(TPP_LINK_ARR((RX) + 1u, tpp_link_rx_slot)) + TPP_LINK_PART(TPP_LINK_ARR((TX) + 1u, tpp_link_tx_slot)) + TPP_LINK_PART(TPP_LINK_ARR(CALLS, tpp_link_call_out)) + TPP_LINK_PART(TPP_LINK_ARR(CALLS, tpp_link_call_in)))
// clang-format on

/** Bytes of state without the slot and frame buffers: the fixed part and the arrays (the
 * figure that spec.md section 13 budgets). */
#define TPP_LINK_STATE_BYTES(CH, RX, TX, CALLS) \
    (TPP_LINK_PART(sizeof(struct tpp_link)) + TPP_LINK_ARRAYS_BYTES(CH, RX, TX, CALLS))

/** State budget of spec.md section 13 for the defaults, without and with counters (bytes,
 * 32-bit targets); the figures with streaming are those of its table. */
#if TPP_LINK_STREAMING
enum {
    /** @{ */
    TPP_LINK_BUDGET = 576,                     /**< the defaults */
    TPP_LINK_BUDGET_WITH_COUNTERS = 716,       /**< the defaults, with counters */
    TPP_LINK_BUDGET_SMALL = 384,               /**< a small device */
    TPP_LINK_BUDGET_SMALL_WITH_COUNTERS = 524, /**< a small device, with counters */
    /** @} */
}; /* NOLINT(performance-enum-size): C11 gives an enum no type */
#else
/** The same budgets for a build without streaming (spec.md section 13). */
enum {
    /** @{ */
    TPP_LINK_BUDGET = 512,                     /**< the defaults */
    TPP_LINK_BUDGET_WITH_COUNTERS = 652,       /**< the defaults, with counters */
    TPP_LINK_BUDGET_SMALL = 352,               /**< a small device */
    TPP_LINK_BUDGET_SMALL_WITH_COUNTERS = 492, /**< a small device, with counters */
    /** @} */
};
#endif
/** What security (256) and call tracing (28, the members of tpp_link_kept) add to the
 * budgets. */
enum {
    TPP_LINK_BUDGET_SECURITY = (TPP_LINK_SECURITY ? 256 : 0) +
        (TPP_LINK_TRACE ? 28 : 0) /**< added by security: spec.md 10.9 says about 230,
                                     docs/security.md section 7 counts */
}; /* NOLINT(performance-enum-size): C11 gives an enum no type */

#if UINTPTR_MAX == 0xFFFFFFFFu
TPP_LINK_STATIC_ASSERT(sizeof(tpp_link_channel) == 28 && sizeof(tpp_link_rx_slot) == 16 &&
                           sizeof(tpp_link_tx_slot) == 24 &&
                           sizeof(tpp_link_call_out) == (TPP_LINK_STREAMING ? 28 : 20) &&
                           sizeof(tpp_link_call_in) == (TPP_LINK_STREAMING ? 16 : 8),
                       "an array element of the state changed its size on 32 bits");
TPP_LINK_STATIC_ASSERT(sizeof(tpp_link_session) == 76 &&
                           sizeof(tpp_link_kept) == (TPP_LINK_STREAMING ? 72 : 64) +
                                                        (TPP_LINK_TRACE ? 28 : 0) &&
                           sizeof(tpp_link_decoder) == 8,
                       "a fixed part of the state changed its size on 32 bits");
#if TPP_LINK_COUNTERS
TPP_LINK_STATIC_ASSERT(TPP_LINK_STATE_BYTES(4, 2, 2, 4) <=
                           (unsigned)TPP_LINK_BUDGET_WITH_COUNTERS +
                               (unsigned)TPP_LINK_BUDGET_SECURITY,
                       "the default state is over the budget of spec.md section 13 "
                       "(TPP_LINK_BUDGET_WITH_COUNTERS)");
TPP_LINK_STATIC_ASSERT(TPP_LINK_STATE_BYTES(2, 1, 1, 2) <=
                           (unsigned)TPP_LINK_BUDGET_SMALL_WITH_COUNTERS +
                               (unsigned)TPP_LINK_BUDGET_SECURITY,
                       "the small-device state is over the budget of spec.md section 13 "
                       "(TPP_LINK_BUDGET_SMALL_WITH_COUNTERS)");
#else
TPP_LINK_STATIC_ASSERT(
    TPP_LINK_STATE_BYTES(4, 2, 2, 4) <=
        (unsigned)TPP_LINK_BUDGET + (unsigned)TPP_LINK_BUDGET_SECURITY,
    "the default state is over the budget of spec.md section 13 (TPP_LINK_BUDGET)");
TPP_LINK_STATIC_ASSERT(TPP_LINK_STATE_BYTES(2, 1, 1, 2) <=
                           (unsigned)TPP_LINK_BUDGET_SMALL +
                               (unsigned)TPP_LINK_BUDGET_SECURITY,
                       "the small-device state is over the budget of spec.md section 13 "
                       "(TPP_LINK_BUDGET_SMALL)");
#endif
#endif

#endif /* TPP_LINK_CORE_STATE_SIZE_H_ */
