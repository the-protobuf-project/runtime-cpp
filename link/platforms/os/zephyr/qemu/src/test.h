// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/os/zephyr/qemu/src/test.h
 * What the parts of the QEMU test of the Zephyr OS port share: the check that counts and
 * prints, the main thread's signal, the helper thread and the end of the run.
 * @ingroup link_os */
#ifndef TPP_ZEPHYR_QEMU_TEST_H_
#define TPP_ZEPHYR_QEMU_TEST_H_

#include <stdint.h>

#include "link/platforms/os/os.h"

/** The signal of the main test thread, which every test waits on. */
extern tpp_os_signal test_sig;

/** Records one check: prints "ok" or "FAIL", the name and the measured value (a value
 * with the top bit set is a negative status), and counts a failure. @param ok non-zero
 * when the check passed @param name the name of the check @param value the measured value
 */
void test_check(int ok, const char *name, uint64_t value);

/** Runs job in the helper thread (priority above the main thread's), which starts at
 * once. The previous job must be done. @param job the job */
void test_helper_run(void (*job)(void));

/** Ends the run: QEMU exits with status (semihosting SYS_EXIT_EXTENDED). Callable from a
 * thread and from an interrupt. @param status the exit status, 0 when every check passed
 */
void test_exit(int status);

/** The ticks of the kernel that a wait may end late by, in milliseconds, rounded up: one
 * tick (a wait ends at a tick) and the millisecond of the clock. @return the slack in
 * milliseconds */
uint64_t test_slack_ms(void);

/** The clock: monotonic, no jump, short waits that end at their time. */
void test_clock(void);

/** wait, wake, wake from an interrupt, a wake that comes first, and the answers for bad
 * arguments. */
void test_os(void);

/** tpp_link_conn_wake from kernel timers (interrupts), on a conn with the wake hooks of
 * the memory driver: before the wait, during it, and at every point of an application
 * loop. */
void test_wake(void);

/** The hand-over queue with two threads and an interrupt as producers and this thread as
 * the consumer. */
void test_handover(void);

#endif /* TPP_ZEPHYR_QEMU_TEST_H_ */
