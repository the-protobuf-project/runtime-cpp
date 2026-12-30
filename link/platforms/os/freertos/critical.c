// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/os/freertos/critical.c The critical section of the FreeRTOS port,
 * plain and ESP-IDF (critical.h); the flavours are those of flavour.h. Add it to a build
 * of a CPU without lock-free atomics. @ingroup link_os */
#include <stdint.h>

#include "link/drivers/shared/critical.h"
#include "link/platforms/os/freertos/flavour.h"

#ifdef TPP_OS_FREERTOS_IDF
/* ESP-IDF: its critical section is a spinlock with the interrupts of the core masked, and
   the SAFE form picks the task or the interrupt call by itself. The one lock is the only
   state outside caller storage; it nests on one core, which is why enter has no saved
   state to return. */
static portMUX_TYPE g_lock = portMUX_INITIALIZER_UNLOCKED;

uint32_t tpp_link_critical_enter(void) {
    portENTER_CRITICAL_SAFE(&g_lock);
    return 0u;
}

void tpp_link_critical_leave(uint32_t saved) {
    (void)saved;
    portEXIT_CRITICAL_SAFE(&g_lock);
}
#else
/* Plain FreeRTOS: the FromISR pair masks interrupts up to
   configMAX_SYSCALL_INTERRUPT_PRIORITY and hands back the old mask, in a task and in an
   interrupt alike (and, with the SMP kernel, takes the lock of both cores). An interrupt
   above that priority must not put into a queue, as the FromISR rule of FreeRTOS says for
   every call. */
uint32_t tpp_link_critical_enter(void) {
    return (uint32_t)taskENTER_CRITICAL_FROM_ISR();
}

void tpp_link_critical_leave(uint32_t saved) {
    taskEXIT_CRITICAL_FROM_ISR((UBaseType_t)saved);
}
#endif
