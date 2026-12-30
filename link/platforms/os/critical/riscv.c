// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/os/critical/riscv.c The critical section of a single-hart RISC-V
 * core for bare metal (critical.h): the machine interrupt enable, MIE, of mstatus.
 * @ingroup link_os */
#include <stdint.h>

#include "link/drivers/shared/critical.h"

#define MSTATUS_MIE 8u  ///< bit 3 of mstatus: machine-mode interrupts on

/* enter clears MIE in one instruction and returns the old mstatus; leave sets MIE again
   only when it was set, so a section inside a section, or a handler that runs with
   interrupts off, leaves them as it found them. The ".option arch" lines let the CSR
   instructions assemble for a -march without _zicsr. */
uint32_t tpp_link_critical_enter(void) {
    uint32_t old;
    __asm__ __volatile__(
        ".option push\n\t.option arch, +zicsr\n\tcsrrci %0, mstatus, %1\n\t.option pop"
        : "=r"(old)
        : "i"(MSTATUS_MIE)
        : "memory");
    return old;
}

void tpp_link_critical_leave(uint32_t saved) {
    if ((saved & MSTATUS_MIE) != 0u) {
        __asm__ __volatile__(
            ".option push\n\t.option arch, +zicsr\n\tcsrsi mstatus, %0\n\t.option pop"
            :
            : "i"(MSTATUS_MIE)
            : "memory");
    } else {
        __asm__ __volatile__(
            ""
            :
            :
            : "memory"); /* the section's end is a compiler barrier either way */
    }
}
