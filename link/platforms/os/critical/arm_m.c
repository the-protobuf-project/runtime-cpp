// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/os/critical/arm_m.c The critical section of an Arm M-profile core
 * (Armv6-M, Armv7-M, Armv8-M; Cortex-M0, M0+, M3, M4, M33...) for bare metal: PRIMASK
 * (critical.h). @ingroup link_os */
#include <stdint.h>

#include "link/drivers/shared/critical.h"

/* PRIMASK is 1 while interrupts (all but NMI and HardFault) are masked. enter returns the
   old value, so a section that an interrupt handler opens while a task is inside one (or
   a handler that runs with interrupts already masked) leaves the mask as it found it. One
   core: nothing else runs. */
uint32_t tpp_link_critical_enter(void) {
    uint32_t primask;
    __asm__ __volatile__("mrs %0, primask\n\tcpsid i" : "=r"(primask) : : "memory");
    return primask;
}

void tpp_link_critical_leave(uint32_t saved) {
    __asm__ __volatile__("msr primask, %0" : : "r"(saved) : "memory");
}
