// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/shared/word.h
 * The 32-bit words that tasks and interrupts share in the drivers (the sequence words and
 * the tail of the hand-over queue, the flags of the Bluetooth sink), for the sources of
 * the drivers only. Each operation is the compiler's C11 atomic builtin where the CPU has
 * lock-free 32-bit atomics, and a short critical section (critical.h) where it has not;
 * critical.h says how the variant is chosen. The lock variant uses no
 * __atomic builtin, so nothing is taken from libatomic. A word must be a uint32_t that is
 * aligned to 4.
 * @ingroup link_shared */
#ifndef TPP_LINK_DRIVERS_SHARED_WORD_H_
#define TPP_LINK_DRIVERS_SHARED_WORD_H_

#include <stdint.h>

#include "link/drivers/shared/critical.h"

#if !TPP_LINK_LOCKED
_Static_assert(
    __GCC_ATOMIC_INT_LOCK_FREE == 2 && sizeof(uint32_t) == sizeof(int),
    "this CPU has no lock-free 32-bit atomics: define TPP_LINK_HANDOVER_LOCK=1");
#endif

/** Reads a word with no ordering (a guess that a later claim checks). @param p the word
 * @return its value */
static inline uint32_t tpp_link_word_peek(const uint32_t *p) {
#if TPP_LINK_LOCKED
    return *(const volatile uint32_t *)p;
#else
    return __atomic_load_n(p, __ATOMIC_RELAXED);
#endif
}

/** Reads a word; what the writer did before its tpp_link_word_store is visible after
 * this. @param p the word @return its value */
static inline uint32_t tpp_link_word_load(const uint32_t *p) {
#if TPP_LINK_LOCKED
    const uint32_t saved = tpp_link_critical_enter();
    const uint32_t v = *(const volatile uint32_t *)p;
    tpp_link_critical_leave(saved);
    return v;
#else
    return __atomic_load_n(p, __ATOMIC_ACQUIRE);
#endif
}

/** Writes a word; what this task did before it is visible to whoever reads the new value
 * with tpp_link_word_load. @param p the word @param v the new value */
static inline void tpp_link_word_store(uint32_t *p, uint32_t v) {
#if TPP_LINK_LOCKED
    const uint32_t saved = tpp_link_critical_enter();
    *(volatile uint32_t *)p = v;
    tpp_link_critical_leave(saved);
#else
    __atomic_store_n(p, v, __ATOMIC_RELEASE);
#endif
}

/** Compare-and-swap: when *p equals *expected, writes v there and returns 1; else puts
 * the current value into *expected and returns 0. It never fails for another reason.
 * @param p the word @param expected the value expected; receives the current one on a
 * failure @param v the new value @return 1 when v was written, else 0 */
static inline int tpp_link_word_claim(uint32_t *p, uint32_t *expected, uint32_t v) {
#if TPP_LINK_LOCKED
    const uint32_t saved = tpp_link_critical_enter();
    const uint32_t now = *(volatile uint32_t *)p;
    const int ok = now == *expected;
    if (ok) {
        *(volatile uint32_t *)p = v;
    } else {
        *expected = now;
    }
    tpp_link_critical_leave(saved);
    return ok;
#else
    return __atomic_compare_exchange_n(p, expected, v, 1, __ATOMIC_RELAXED,
                                       __ATOMIC_RELAXED);
#endif
}

/** Makes every write of this task before it visible to a task that later reads a word
 * with tpp_link_word_load. */
static inline void tpp_link_word_publish(void) {
#if TPP_LINK_LOCKED
    tpp_link_critical_leave(tpp_link_critical_enter());
#else
    __atomic_thread_fence(__ATOMIC_RELEASE);
#endif
}

#endif /* TPP_LINK_DRIVERS_SHARED_WORD_H_ */
