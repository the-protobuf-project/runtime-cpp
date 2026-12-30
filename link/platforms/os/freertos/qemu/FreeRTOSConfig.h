// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/os/freertos/qemu/FreeRTOSConfig.h
 * The kernel configuration of the QEMU test of the FreeRTOS OS port: the upstream kernel
 * with the ARM_CM3 port on the machine mps2-an385 (Cortex-M3, 25 MHz). Static allocation
 * only, so there is no heap, and no timer task. TPP_TEST_INITIAL_TICK (set by run.sh) is
 * the tick count at boot, close below a wrap of the 32-bit counter, so that the test sees
 * the tick count wrap. TPP_TEST_TICKLESS (set by run.sh, 0 or 1) is
 * configUSE_TICKLESS_IDLE: the second configuration, in which the idle task stops the
 * tick and sleeps (api.md section 7.1, test_tickless.c).
 * @ingroup link_os */
#ifndef TPP_FREERTOS_QEMU_FREERTOSCONFIG_H_
#define TPP_FREERTOS_QEMU_FREERTOSCONFIG_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Called by configASSERT: prints the place and ends the run as a failure. @param file
 * the source file of the assert @param line its line */
void tpp_test_assert_failed(const char *file, int line);

#ifdef __cplusplus
}
#endif

/** Tick count at boot. */
#ifndef TPP_TEST_INITIAL_TICK
#define TPP_TEST_INITIAL_TICK 0xFFFFFED4u
#endif
/** The tick count at boot. */
#define configINITIAL_TICK_COUNT TPP_TEST_INITIAL_TICK
/** The clock of the CPU and of SysTick: the SYSCLK of the mps2-an385, 25 MHz. */
#define configCPU_CLOCK_HZ 25000000u
/** One tick per millisecond, so that a tick count is a millisecond count. */
#define configTICK_RATE_HZ 1000u
/** The tick count has 32 bits, which the port widens. */
#define configTICK_TYPE_WIDTH_IN_BITS TICK_TYPE_WIDTH_32_BITS
/** Preemptive scheduling. */
#define configUSE_PREEMPTION 1
/** The port's count-leading-zeros task selection. */
#define configUSE_PORT_OPTIMISED_TASK_SELECTION 1
/** 1 for the tickless configuration; 0 (the first configuration): the tick runs all the
 * time. */
#ifndef TPP_TEST_TICKLESS
#define TPP_TEST_TICKLESS 0
#endif
/** Tickless idle, or not, as TPP_TEST_TICKLESS says. */
#define configUSE_TICKLESS_IDLE TPP_TEST_TICKLESS
/** Counts the clock interrupts that the kernel handled (test_tickless.c): a suppressed
 * sleep takes none for the ticks it covers. */
extern volatile uint32_t tpp_test_tick_interrupts;
/** Counts the sleeps that the idle task started with the tick stopped (the port calls
 * this before it waits for an interrupt). */
extern volatile uint32_t tpp_test_suppressed_sleeps;
/** One more clock interrupt handled. */
#define traceTASK_INCREMENT_TICK(xTickCount) \
    (tpp_test_tick_interrupts = tpp_test_tick_interrupts + 1u)
/** One more sleep with the tick stopped. */
#define configPRE_SLEEP_PROCESSING(xExpectedIdleTime) \
    (tpp_test_suppressed_sleeps = tpp_test_suppressed_sleeps + 1u)
/** Priorities 0 (idle) to 4. */
#define configMAX_PRIORITIES 5
/** Words of the idle task's stack. */
#define configMINIMAL_STACK_SIZE 128
/** Characters of a task name. */
#define configMAX_TASK_NAME_LEN 8
/** The idle task yields to a task of its own priority. */
#define configIDLE_SHOULD_YIELD 1
/** Task notifications: the signal of the OS port is one. */
#define configUSE_TASK_NOTIFICATIONS 1
/** One notification per task: index 0. */
#define configTASK_NOTIFICATION_ARRAY_ENTRIES 1
/** No mutexes. */
#define configUSE_MUTEXES 0
/** No counting semaphores. */
#define configUSE_COUNTING_SEMAPHORES 0
/** No queue registry. */
#define configQUEUE_REGISTRY_SIZE 0
/** No old names of the API. */
#define configENABLE_BACKWARD_COMPATIBILITY 0
/** Tasks come from static memory. */
#define configSUPPORT_STATIC_ALLOCATION 1
/** No heap: nothing of the kernel allocates. */
#define configSUPPORT_DYNAMIC_ALLOCATION 0
/** The kernel supplies the memory of the idle task. */
#define configKERNEL_PROVIDED_STATIC_MEMORY 1
/** No idle hook. */
#define configUSE_IDLE_HOOK 0
/** No tick hook. */
#define configUSE_TICK_HOOK 0
/** No timer task. */
#define configUSE_TIMERS 0
/** Stack overflow check by the pattern; vApplicationStackOverflowHook reports it. */
#define configCHECK_FOR_STACK_OVERFLOW 2
/** Priority bits of the NVIC of the machine. */
#define configPRIO_BITS 3
/** The lowest urgency: the kernel's own interrupts. */
#define configKERNEL_INTERRUPT_PRIORITY (7u << (8u - configPRIO_BITS))
/** The most urgent interrupt that may call a FromISR function; the test interrupt is less
 * urgent than this. */
#define configMAX_SYSCALL_INTERRUPT_PRIORITY (4u << (8u - configPRIO_BITS))
/** A failed assertion ends the run. */
#define configASSERT(x) ((x) ? (void)0 : tpp_test_assert_failed(__FILE__, __LINE__))
/** vTaskDelay is used by the test. */
#define INCLUDE_vTaskDelay 1
/** xTaskGetCurrentTaskHandle is used by the OS port. */
#define INCLUDE_xTaskGetCurrentTaskHandle 1
/** vTaskSuspend: a task that is done suspends itself. */
#define INCLUDE_vTaskSuspend 1
/** The vector table of startup.c names the handlers the usual way. */
#define vPortSVCHandler SVC_Handler
/** The PendSV handler of the port. */
#define xPortPendSVHandler PendSV_Handler
/** The SysTick handler of the port. */
#define xPortSysTickHandler SysTick_Handler

#endif /* TPP_FREERTOS_QEMU_FREERTOSCONFIG_H_ */
