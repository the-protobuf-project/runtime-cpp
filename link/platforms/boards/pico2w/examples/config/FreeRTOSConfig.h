// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/boards/pico2w/examples/config/FreeRTOSConfig.h
 * The kernel configuration of the build tests of the board pico2w (api.md section 7.1):
 * upstream FreeRTOS-Kernel V11.3.3 with its RP2350_ARM_NTZ port (Cortex-M33, no
 * TrustZone), on ONE core: FreeRTOS runs on core 0, so the SDK's async context of the
 * radio (async_context_freertos) needs no core affinity. A project may use both cores
 * (configNUMBER_OF_CORES 2 with configUSE_CORE_AFFINITY 1); Link needs only what the OS
 * port needs (os.c): a 32-bit tick count, task notifications and
 * xTaskGetCurrentTaskHandle. Dynamic allocation (heap_4) is for the radio's tasks, queues
 * and timers; Link allocates nothing. COMPILES ONLY.
 * @ingroup link_boards */
#ifndef TPP_PICO2W_FREERTOSCONFIG_H_
#define TPP_PICO2W_FREERTOSCONFIG_H_

/** The cores FreeRTOS runs on. */
#define configNUMBER_OF_CORES 1
/** The clock of the core: the SDK's default of the RP2350, 150 MHz (SysTick runs from
 * it). */
#define configCPU_CLOCK_HZ 150000000u
/** One tick per millisecond, so that a tick count is a millisecond count. */
#define configTICK_RATE_HZ 1000u
/** The tick count has 32 bits (the OS port widens it). */
#define configTICK_TYPE_WIDTH_IN_BITS TICK_TYPE_WIDTH_32_BITS
/** Preemptive scheduling. */
#define configUSE_PREEMPTION 1
/** No tickless idle. */
#define configUSE_TICKLESS_IDLE 0
/** Priorities 0 (idle) to 7. */
#define configMAX_PRIORITIES 8
/** Words of the idle task's stack. */
#define configMINIMAL_STACK_SIZE 256
/** Characters of a task name. */
#define configMAX_TASK_NAME_LEN 12
/** The idle task yields to a task of its own priority. */
#define configIDLE_SHOULD_YIELD 1
/** Task notifications: the signal of the OS port is one. */
#define configUSE_TASK_NOTIFICATIONS 1
/** One notification per task: index 0. */
#define configTASK_NOTIFICATION_ARRAY_ENTRIES 1
/** Mutexes: lwIP and the radio's async context use them. */
#define configUSE_MUTEXES 1
/** Recursive mutexes: the async context's lock is one. */
#define configUSE_RECURSIVE_MUTEXES 1
/** Counting semaphores: lwIP's. */
#define configUSE_COUNTING_SEMAPHORES 1
/** No queue registry. */
#define configQUEUE_REGISTRY_SIZE 0
/** The old names of the API (portTICK_RATE_MS): lwIP's sys_arch for FreeRTOS uses them.
 */
#define configENABLE_BACKWARD_COMPATIBILITY 1
/** Tasks may come from static memory. */
#define configSUPPORT_STATIC_ALLOCATION 1
/** And from the heap (heap_4: FreeRTOS-Kernel-Heap4). */
#define configSUPPORT_DYNAMIC_ALLOCATION 1
/** The kernel supplies the memory of the idle and timer tasks. */
#define configKERNEL_PROVIDED_STATIC_MEMORY 1
/** The size of the heap, in bytes (lwIP, the radio and BTstack's tasks). */
#define configTOTAL_HEAP_SIZE (96u * 1024u)
/** The timer task: the async context of the radio runs its work from it. */
#define configUSE_TIMERS 1
/** The priority of the timer task. */
#define configTIMER_TASK_PRIORITY (configMAX_PRIORITIES - 1)
/** The length of its command queue. */
#define configTIMER_QUEUE_LENGTH 10
/** Words of its stack. */
#define configTIMER_TASK_STACK_DEPTH 1024
/** No idle hook. */
#define configUSE_IDLE_HOOK 0
/** No tick hook. */
#define configUSE_TICK_HOOK 0
/** No stack overflow check. */
#define configCHECK_FOR_STACK_OVERFLOW 0
/** The port uses the floating point unit. */
#define configENABLE_FPU 1
/** No memory protection unit. */
#define configENABLE_MPU 0
/** No TrustZone: the kernel runs in the only (secure) state. */
#define configENABLE_TRUSTZONE 0
/** Idem. */
#define configRUN_FREERTOS_SECURE_ONLY 1
/** The most urgent interrupt that may call a FromISR function (the port's value for the
 * RP2350: 16, so that the upper priorities stay free). */
#define configMAX_SYSCALL_INTERRUPT_PRIORITY 16
/** The SDK's own sleeps and locks wait through the kernel. */
#define configSUPPORT_PICO_SYNC_INTEROP 1
/** The SDK's time functions wait through the kernel. */
#define configSUPPORT_PICO_TIME_INTEROP 1
/** A failed assertion stops here. */
// clang-format off
#define configASSERT(x) do { if (!(x)) { for (;;) {} } } while (0)
// clang-format on
/** The calls of the API that the board and the radio use. */
#define INCLUDE_vTaskDelay 1
/** Idem. */
#define INCLUDE_vTaskDelete 1
/** Idem. */
#define INCLUDE_vTaskSuspend 1
/** Idem. */
#define INCLUDE_xTaskGetCurrentTaskHandle 1
/** Idem. */
#define INCLUDE_xTaskGetSchedulerState 1
/** Idem. */
#define INCLUDE_xTimerPendFunctionCall 1
/** Idem. */
#define INCLUDE_vTaskPrioritySet 1
/** Idem. */
#define INCLUDE_uxTaskPriorityGet 1
/** Idem: the async context asks who holds its lock. */
#define INCLUDE_xSemaphoreGetMutexHolder 1

#endif /* TPP_PICO2W_FREERTOSCONFIG_H_ */
