// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/shared/critical_host.c The critical section of a computer and the
 * test double of the hand-over tests; see critical_host.h. One global mutex and four
 * counters: a host file. @ingroup link_shared */
#define _POSIX_C_SOURCE                                                              \
    200809L /**< pthread_mutex_t: the file is built as strict C11.                   \
               NOLINT(bugprone-reserved-identifier,cert-dcl37-c,cert-dcl51-cpp): the \
               name is that of POSIX */
#include "link/drivers/shared/critical_host.h"

#include <pthread.h>

#include "link/drivers/shared/critical.h"

/// the one mutex of every critical section of the process
static pthread_mutex_t g_mutex = PTHREAD_MUTEX_INITIALIZER;
/// the sections this thread is inside: the mutex is taken at 0 and given back at the
/// return to 0
static _Thread_local uint32_t t_depth;
static uint32_t g_enters; /**< the enters since the last reset */
static uint32_t g_leaves; /**< the leaves since the last reset */
/// the deepest nesting of one thread since the last reset
static uint32_t g_max_depth;
/// the leaves with no enter, or with a token that is not the one of the latest enter of
/// the thread
static uint32_t g_violations;

uint32_t tpp_link_critical_enter(void) {
    if (t_depth == 0u) {
        (void)pthread_mutex_lock(&g_mutex);
    }
    const uint32_t token = t_depth++;
    __atomic_fetch_add(&g_enters, 1u, __ATOMIC_RELAXED);
    if (t_depth >
        __atomic_load_n(
            &g_max_depth,
            __ATOMIC_RELAXED)) { /* the mutex is held, so no other thread writes it */
        __atomic_store_n(&g_max_depth, t_depth, __ATOMIC_RELAXED);
    }
    return token;
}

void tpp_link_critical_leave(uint32_t saved) {
    __atomic_fetch_add(&g_leaves, 1u, __ATOMIC_RELAXED);
    if (t_depth == 0u || saved != t_depth - 1u) {
        __atomic_fetch_add(&g_violations, 1u, __ATOMIC_RELAXED);
        if (t_depth == 0u) {
            return; /* not inside: the mutex is not ours to give back */
        }
    }
    if (--t_depth == 0u) {
        (void)pthread_mutex_unlock(&g_mutex);
    }
}

void tpp_link_critical_host_stats(tpp_link_critical_stats *out) {
    out->enters = __atomic_load_n(&g_enters, __ATOMIC_RELAXED);
    out->leaves = __atomic_load_n(&g_leaves, __ATOMIC_RELAXED);
    out->max_depth = __atomic_load_n(&g_max_depth, __ATOMIC_RELAXED);
    out->violations = __atomic_load_n(&g_violations, __ATOMIC_RELAXED);
}

void tpp_link_critical_host_reset(void) {
    __atomic_store_n(&g_enters, 0u, __ATOMIC_RELAXED);
    __atomic_store_n(&g_leaves, 0u, __ATOMIC_RELAXED);
    __atomic_store_n(&g_max_depth, 0u, __ATOMIC_RELAXED);
    __atomic_store_n(&g_violations, 0u, __ATOMIC_RELAXED);
}
