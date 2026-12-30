// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/shared/critical_host.h
 * The critical section of a computer (posix threads), and the test double of the
 * hand-over tests: a mutex that is held from enter to leave, which counts every call and
 * checks that they are balanced. It supplies tpp_link_critical_enter and _leave of
 * critical.h for a build that forces the lock variant on a computer
 * (-DTPP_LINK_HANDOVER_LOCK=1, the Bazel setting //link/drivers/shared:lock); it is not
 * for a device. The token that enter returns is the nesting depth before it, so a leave
 * that is out of order or has no enter is seen.
 * @ingroup link_shared */
#ifndef TPP_LINK_DRIVERS_SHARED_CRITICAL_HOST_H_
#define TPP_LINK_DRIVERS_SHARED_CRITICAL_HOST_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** What the double has seen since the last reset. */
typedef struct tpp_link_critical_stats {
    uint32_t enters; /**< calls of tpp_link_critical_enter */
    uint32_t leaves; /**< calls of tpp_link_critical_leave */
    /// the deepest nesting of one thread: 1 when no section is inside another
    uint32_t max_depth;
    /// leaves with no enter, or with a token that is not the one of the latest enter of
    /// the thread
    uint32_t violations;
} tpp_link_critical_stats;

/** Copies the counters into out. Call it when no other thread is inside a section.
 * @param out receives the counters */
void tpp_link_critical_host_stats(tpp_link_critical_stats *out);

/** Sets every counter to zero. Call it when no thread is inside a section. */
void tpp_link_critical_host_reset(void);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_DRIVERS_SHARED_CRITICAL_HOST_H_ */
