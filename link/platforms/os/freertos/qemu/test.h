// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/os/freertos/qemu/test.h
 * What the parts of the QEMU test share: the check that counts and prints, the main
 * task's signal and the helper task.
 * @ingroup link_os */
#ifndef TPP_FREERTOS_QEMU_TEST_H_
#define TPP_FREERTOS_QEMU_TEST_H_

#include <stdint.h>

#include "link/platforms/os/os.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The signal of the main test task, which every test waits on. */
extern tpp_os_signal test_sig;

/** Records one check: prints "ok" or "FAIL", the name and the measured value (a value
 * with the top bit set is a negative status), and counts a failure. @param ok non-zero
 * when the check passed @param name the name of the check @param value the measured value
 */
void test_check(int ok, const char *name, uint64_t value);

/** Runs job in the helper task (priority above the main task's), which starts at once.
 * The previous job must be done. @param job the job */
void test_helper_run(void (*job)(void));

/** The clock across the wrap of the tick counter, and the timeouts around it. */
void test_clock(void);

/** The clock through the sleeps of tickless idle, against a counter that does not depend
 * on the kernel's tick (it runs in both configurations). */
void test_tickless(void);

/** wait, wake, wake from an interrupt and a wake that comes first. */
void test_os(void);

/** tpp_link_conn_wake from interrupts of timer 0, on a conn with the wake hooks of the
 * memory driver: before the wait, during it, and at every point of an application loop.
 */
void test_wake(void);

/** The hand-over queue with two tasks and an interrupt as producers and this task as the
 * consumer. */
void test_handover(void);

#ifdef __cplusplus
}
#endif

#endif /* TPP_FREERTOS_QEMU_TEST_H_ */
