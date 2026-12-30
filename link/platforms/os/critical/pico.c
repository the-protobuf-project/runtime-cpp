// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/os/critical/pico.c The critical section of the Raspberry Pi Pico
 * SDK without an RTOS (critical.h): one hardware spinlock, which also masks the
 * interrupts of the calling core. NOT COMPILED yet: no Pico SDK on this machine.
 * @ingroup link_os */
#include <stdint.h>

#include "hardware/sync.h"
#include "link/drivers/shared/critical.h"

/* A striped spinlock (the SDK leaves 16 to 23 to the application's use): taking it masks
   this core's interrupts and keeps the other core out, so it is right on the two cores of
   an RP2040 (Cortex-M0+, no atomics) as well. enter returns the interrupt state that
   spin_lock_blocking saved, and leave gives it back. Sections must not nest on one core:
   the library never nests. */
uint32_t tpp_link_critical_enter(void) {
    return spin_lock_blocking(spin_lock_instance(PICO_SPINLOCK_ID_STRIPED_FIRST));
}

void tpp_link_critical_leave(uint32_t saved) {
    spin_unlock(spin_lock_instance(PICO_SPINLOCK_ID_STRIPED_FIRST), saved);
}
