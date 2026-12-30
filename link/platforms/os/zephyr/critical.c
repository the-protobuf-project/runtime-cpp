// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/os/zephyr/critical.c The critical section of the Zephyr port
 * (critical.h): irq_lock on one core, a spinlock on SMP. Add it to a build of a CPU
 * without lock-free atomics. @ingroup link_os */
#include <stdint.h>
#include <zephyr/kernel.h>

#include "link/drivers/shared/critical.h"

#ifdef CONFIG_SMP
/* More than one core: irq_lock masks only this core, so one spinlock (which also masks
 * this core's interrupts) guards the words. It is the only state outside caller storage.
 */
static struct k_spinlock g_lock;

uint32_t tpp_link_critical_enter(void) {
    return (uint32_t)k_spin_lock(&g_lock).key;
}

void tpp_link_critical_leave(uint32_t saved) {
    const k_spinlock_key_t key = {.key = (unsigned int)saved};
    k_spin_unlock(&g_lock, key);
}
#else
/* One core: irq_lock returns the old lock key and works in a thread and in an interrupt
 * handler; irq_unlock restores it, so sections nest. */
uint32_t tpp_link_critical_enter(void) {
    return (uint32_t)irq_lock();
}

void tpp_link_critical_leave(uint32_t saved) {
    irq_unlock((unsigned int)saved);
}
#endif
