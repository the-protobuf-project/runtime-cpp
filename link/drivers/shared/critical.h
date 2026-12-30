// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/shared/critical.h
 * The critical section of the hand-over queue (api.md section 7.1), for a CPU that has no
 * lock-free 32-bit compare-and-swap (Cortex-M0 and M0+, RISC-V without the A extension).
 * On such a CPU handover.c and the flags of the Bluetooth sink guard their words with
 * this section instead of atomic instructions; on a CPU that has them nothing here is
 * called and nothing needs to be supplied.
 *
 * The platform supplies the two functions below. They must work in a task and in an
 * interrupt handler, never block, and keep the section short (the queue holds it for a
 * few instructions, never while it copies a record). The word that enter returns is the
 * state to restore, so that a section inside a section (an interrupt that arrives while a
 * task is in one) is also correct. The library never nests two sections itself. What
 * supplies them on each platform is in link/platforms/ports.md.
 *
 * The variant is chosen at compile time: TPP_LINK_LOCKED is 1 when
 * __GCC_ATOMIC_INT_LOCK_FREE is not 2, and the build can force it with
 * -DTPP_LINK_HANDOVER_LOCK=1 (the Bazel setting //link/drivers/shared:lock does that on a
 * computer, for the tests), or force the other with 0.
 * @ingroup link_shared */
#ifndef TPP_LINK_DRIVERS_SHARED_CRITICAL_H_
#define TPP_LINK_DRIVERS_SHARED_CRITICAL_H_

#include <stdint.h>

#ifdef TPP_LINK_HANDOVER_LOCK
/** 1 when the queue and the flags use the critical section: forced by
 * TPP_LINK_HANDOVER_LOCK (any nonzero value), else when the CPU lacks lock-free 32-bit
 * atomics. */
#define TPP_LINK_LOCKED ((TPP_LINK_HANDOVER_LOCK) != 0)
#elif defined(__GCC_ATOMIC_INT_LOCK_FREE) && __GCC_ATOMIC_INT_LOCK_FREE == 2
/** 1 when the queue and the flags use the critical section: forced by
 * TPP_LINK_HANDOVER_LOCK (any nonzero value), else when the CPU lacks lock-free 32-bit
 * atomics. */
#define TPP_LINK_LOCKED 0
#else
/** 1 when the queue and the flags use the critical section: forced by
 * TPP_LINK_HANDOVER_LOCK (any nonzero value), else when the CPU lacks lock-free 32-bit
 * atomics. */
#define TPP_LINK_LOCKED 1
#endif

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Enters the critical section: no other task, interrupt handler or core runs the code
 that is guarded by it until the matching leave. Any task and
 * any interrupt handler; never blocks for long. Returns the state that leave gives back
 (the previous interrupt mask, a key): the caller keeps it
 * and passes it to the matching leave, which makes a section inside a section correct.
 @return the state that leave gives back */
uint32_t tpp_link_critical_enter(void);

/** Leaves the critical section that the enter which returned saved began, and restores
 * what it changed. Called once for every enter, in the reverse order. @param saved what
 * the matching enter returned */
void tpp_link_critical_leave(uint32_t saved);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_DRIVERS_SHARED_CRITICAL_H_ */
