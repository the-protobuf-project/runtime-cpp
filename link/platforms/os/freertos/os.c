// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/os/freertos/os.c The OS port of FreeRTOS: a clock and a signal
 * (link/platforms/os/os.h; the flavours are in flavour.h). One source, no heap, no table.
 * @ingroup link_os */
#include "link/platforms/os/os.h"

#include <stdatomic.h>
#include <stddef.h>
#include <stdint.h>

#include "link/platforms/os/freertos/flavour.h"
#include "link/platforms/os/freertos/ticks.h"
#include "tpp/link/codes.h"

/* The state of a signal is one pointer, the task that waits (the one that called init): a
 * task notification keeps a wake that came early. */
TPP_LINK_STATIC_ASSERT(sizeof(void *) <= TPP_OS_SIGNAL_BYTES,
                       "a task handle fits in the caller's storage");
TPP_LINK_STATIC_ASSERT(sizeof(TickType_t) == 4u, "the clock widens a 32-bit tick count");
TPP_LINK_STATIC_ASSERT(configTICK_RATE_HZ >= 1u, "a tick rate");

#ifndef TPP_OS_FLAVOUR_NOW_MS
/** The widening of the tick count (ticks.h): its one word is the only state outside
 * caller storage. A call is needed once per 2^31 ticks; wait makes one at least that
 * often. */
static tpp_os_ticks tick_state;

/** The tick count of the kernel, for a task or for an interrupt handler. @return the
 * 32-bit count */
static uint32_t read_ticks(void) {
    return (uint32_t)TPP_OS_TICKS();
}
#endif

uint64_t tpp_os_now_ms(void) {
#ifdef TPP_OS_FLAVOUR_NOW_MS
    return TPP_OS_FLAVOUR_NOW_MS();
#else
    return tpp_os_ticks_to_ms(tpp_os_ticks_widen(&tick_state, read_ticks),
                              configTICK_RATE_HZ);
#endif
}

int32_t tpp_os_signal_init(tpp_os_signal *s) {
    if (s == NULL || TPP_OS_IN_ISR()) {
        return TPP_LINK_E_IO;
    }
    const TaskHandle_t self = xTaskGetCurrentTaskHandle();
    if (self == NULL) { /* the scheduler has not started */
        return TPP_LINK_E_IO;
    }
    s->align_ptr_ = self;
    (void)ulTaskNotifyTakeIndexed(
        TPP_OS_NOTIFY_INDEX, pdTRUE,
        0); /* a wake of an earlier life of the task is not this signal's */
    return TPP_LINK_OK;
}

void tpp_os_signal_deinit(tpp_os_signal *s) {
    if (s != NULL) {
        s->align_ = 0u; /* the whole union is a pointer or a 64-bit word: zeroed, as the
                           contract says */
        s->align_ptr_ = NULL;
    }
}

/** The most ticks of one block: far below the 2^31 that the clock can follow, so that a
 * wait for ever wakes now and then and reads the clock. */
#define TPP_OS_CHUNK_TICKS 0x40000000u

/** The ticks that cover ms milliseconds, rounded up, at most one chunk. @param ms the
 * milliseconds @return the ticks */
static TickType_t ticks_for(uint64_t ms) {
    if (ms >= (uint64_t)TPP_OS_CHUNK_TICKS * 1000u / configTICK_RATE_HZ) {
        return (TickType_t)TPP_OS_CHUNK_TICKS;
    }
    return (TickType_t)((ms * configTICK_RATE_HZ + 999u) / 1000u);
}

int32_t tpp_os_signal_wait(tpp_os_signal *s, uint64_t until_ms) {
    if (s == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (TPP_OS_IN_ISR() || s->align_ptr_ == NULL ||
        s->align_ptr_ != xTaskGetCurrentTaskHandle()) {
        return TPP_LINK_E_BAD_STATE; /* only the task that owns the signal can wait on its
                                        notification */
    }
    for (;;) {
        const uint64_t now = tpp_os_now_ms();
        const TickType_t ticks = until_ms > now ? ticks_for(until_ms - now)
                                                : 0u; /* 0: only look at a kept wake */
        if (ulTaskNotifyTakeIndexed(TPP_OS_NOTIFY_INDEX, pdTRUE, ticks) != 0u) {
            return 1;
        }
        if (tpp_os_now_ms() >= until_ms) { /* the first tick of a block is short: block
                                              again until the time has come */
            return 0;
        }
    }
}

void tpp_os_signal_wake_from_isr(tpp_os_signal *s) {
    if (s != NULL && s->align_ptr_ != NULL) {
        BaseType_t woken = pdFALSE;
        (void)xTaskNotifyIndexedFromISR((TaskHandle_t)s->align_ptr_, TPP_OS_NOTIFY_INDEX,
                                        1u, eSetBits, &woken);
        TPP_OS_YIELD_FROM_ISR(woken);
    }
}

/* One call that is right in a task and in an interrupt handler (api.md section 7.2): the
   kernel asserts on the plain call in a handler, so a handler takes the FromISR call and
   the yield, and a task the plain one. A signal that was never initialised holds no task:
   the wake does nothing. */
void tpp_os_signal_wake(tpp_os_signal *s) {
    if (s == NULL || s->align_ptr_ == NULL) {
        return;
    }
    if (TPP_OS_IN_ISR()) {
        tpp_os_signal_wake_from_isr(s);
        return;
    }
    (void)xTaskNotifyIndexed((TaskHandle_t)s->align_ptr_, TPP_OS_NOTIFY_INDEX, 1u,
                             eSetBits); /* bit set: wakes coalesce */
}
