// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/os/freertos/flavour.h
 * Everything in which the flavours of FreeRTOS differ, for os.c (api.md section 7.1): the
 * include paths, the test for "in an interrupt", the yield call at the end of an
 * interrupt and the clock. os.c has no other conditional. The build chooses the flavour:
 * it defines TPP_OS_FREERTOS_IDF for ESP-IDF, TPP_OS_FREERTOS_PICO for the Raspberry Pi
 * Pico SDK, and nothing for plain FreeRTOS, where it must put FreeRTOSConfig.h and the
 * port's directory on the include path. The clock of plain FreeRTOS is the tick count
 * widened to 64 bits (os.c); the other two read a hardware counter that does not depend
 * on the kernel's tick, so that neither tickless idle nor a masked interrupt changes it.
 * Nothing here needs SMP calls: the task notifications that os.c uses take the kernel's
 * own critical section (a spinlock with two cores), and the clock of ESP-IDF is
 * esp_timer, which both cores read.
 * @ingroup link_os */
#ifndef TPP_PLATFORMS_OS_FREERTOS_FLAVOUR_H_
#define TPP_PLATFORMS_OS_FREERTOS_FLAVOUR_H_

#include <stdint.h>

#ifdef TPP_OS_FREERTOS_IDF
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

/** True in an interrupt handler (ESP-IDF's name; the kernel asserts on the plain calls
 * there). */
#define TPP_OS_IN_ISR() (xPortInIsrContext() != 0)

/** The clock of ESP-IDF: microseconds since boot from esp_timer, in milliseconds. It
 * never wraps in practice and is read from any task or interrupt. */
#define TPP_OS_FLAVOUR_NOW_MS() ((uint64_t)esp_timer_get_time() / 1000u)
#else
#include "FreeRTOS.h"
#include "task.h"

#ifdef portCHECK_IF_IN_ISR
/** True in an interrupt handler: the test of the port (the Pico ports have one). */
#define TPP_OS_IN_ISR() (portCHECK_IF_IN_ISR() != 0)
#else
/** True in an interrupt handler: the test of the Cortex-M ports. */
#define TPP_OS_IN_ISR() (xPortIsInsideInterrupt() != 0)
#endif

#ifdef TPP_OS_FREERTOS_PICO
#include "hardware/timer.h"

/**
 * The clock of the Pico SDK: the 64-bit microsecond counter of the timer peripheral, in
 * milliseconds. It counts from power up, never wraps, and is read with no interrupt and
 * no lock, so a task, an interrupt handler and the other core may all call it. It is not
 * the kernel's tick count, which falls behind while interrupts are masked (a flash erase
 * or write masks them for tens of milliseconds and more).
 */
#define TPP_OS_FLAVOUR_NOW_MS() (time_us_64() / 1000u)
#else
/** The tick count: the call for an interrupt handler or for a task. The generic clock
 * widens it to 64 bits (os.c). */
#define TPP_OS_TICKS() \
    (TPP_OS_IN_ISR() ? xTaskGetTickCountFromISR() : xTaskGetTickCount())
#endif
#endif

/** At the end of an interrupt handler: switch to the task that the handler woke, when it
 * has a higher priority (the argument is the flag the FromISR call set). */
#define TPP_OS_YIELD_FROM_ISR(woken) portYIELD_FROM_ISR(woken)

/** The task notification index of the signal, so that a task keeps index 0 for others.
 * Needs configTASK_NOTIFICATION_ARRAY_ENTRIES above this. */
#ifndef TPP_OS_NOTIFY_INDEX
#define TPP_OS_NOTIFY_INDEX 0
#endif

#endif /* TPP_PLATFORMS_OS_FREERTOS_FLAVOUR_H_ */
