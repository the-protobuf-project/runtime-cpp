/**
 * @file flavour.h
 * Everything in which ESP-IDF's FreeRTOS differs from plain FreeRTOS, for os.c (api.md section 7.1): the include paths, the test for "in an
 * interrupt", the yield call at the end of an interrupt and the clock. os.c has no other conditional. The build chooses the flavour: it defines
 * TPP_OS_FREERTOS_IDF for ESP-IDF and defines nothing for plain FreeRTOS, where it must put FreeRTOSConfig.h and the port's directory on the include path.
 * Nothing here needs SMP calls: the task notifications that os.c uses take the kernel's own critical section (a spinlock with two cores), and the
 * clock of ESP-IDF is esp_timer, which both cores read.
 */
#ifndef TPP_PLATFORMS_OS_FREERTOS_FLAVOUR_H_
#define TPP_PLATFORMS_OS_FREERTOS_FLAVOUR_H_

#include <stdint.h>

#ifdef TPP_OS_FREERTOS_IDF
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

/** True in an interrupt handler (ESP-IDF's name; the kernel asserts on the plain calls there). */
#define TPP_OS_IN_ISR() (xPortInIsrContext() != 0)

/** The clock of ESP-IDF: microseconds since boot from esp_timer, in milliseconds. It never wraps in practice and is read from any task or interrupt. */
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

/** The tick count: the call for an interrupt handler or for a task. The generic clock widens it to 64 bits (os.c). */
#define TPP_OS_TICKS() (TPP_OS_IN_ISR() ? xTaskGetTickCountFromISR() : xTaskGetTickCount())
#endif

/** At the end of an interrupt handler: switch to the task that the handler woke, when it has a higher priority (the argument is the flag the FromISR call set). */
#define TPP_OS_YIELD_FROM_ISR(woken) portYIELD_FROM_ISR(woken)

/** The task notification index of the signal, so that a task keeps index 0 for others. Needs configTASK_NOTIFICATION_ARRAY_ENTRIES above this. */
#ifndef TPP_OS_NOTIFY_INDEX
#define TPP_OS_NOTIFY_INDEX 0
#endif

#endif /* TPP_PLATFORMS_OS_FREERTOS_FLAVOUR_H_ */
