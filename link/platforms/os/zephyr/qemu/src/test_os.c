// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/os/zephyr/qemu/src/test_os.c The OS port on the kernel: a wait
 * ends at its time, a wake from a thread or an interrupt ends it, a wake that came first
 * is kept, wakes coalesce. @ingroup link_os */
#include <zephyr/kernel.h>

#include "test.h"
#include "tpp/link/codes.h"

/// What a wait in the interrupt returned; 99 until it ran.
static volatile int32_t isr_wait_rc = 99;
/// What an init in the interrupt returned; 99 until it ran.
static volatile int32_t isr_init_rc = 99;
/// The kernel timer whose handler is the interrupt of the tests.
static struct k_timer timer;
/// A signal that the interrupt tries to initialise.
static tpp_os_signal scratch;

/** In the interrupt (the handler of a kernel timer runs in the interrupt of the system
 * clock): a wait and an init are refused; then the wake. @param t the timer (not used) */
static void hook_refuse_then_wake(struct k_timer *t) {
    (void)t;
    isr_wait_rc = tpp_os_signal_wait(&test_sig, 0u);
    isr_init_rc = tpp_os_signal_init(&scratch);
    tpp_os_signal_wake_from_isr(&test_sig);
}

/** Timer callback: wakes the test signal from an interrupt. @param t the timer (not used)
 */
static void hook_wake(struct k_timer *t) {
    (void)t;
    tpp_os_signal_wake_from_isr(&test_sig);
}

/** A job of another thread: sleeps 20 ms, then wakes the test signal. */
static void job_sleep_then_wake(void) {
    k_sleep(K_MSEC(20));
    tpp_os_signal_wake(&test_sig);
}

/** Waits on test_sig until now + ms; the milliseconds that passed go to *elapsed.
 * @param ms the milliseconds to wait (UINT64_MAX: for ever) @param elapsed receives the
 * milliseconds that passed @return what the wait returned */
static int32_t wait_for(uint64_t ms, uint64_t *elapsed) {
    const uint64_t start = tpp_os_now_ms();
    const int32_t rc =
        tpp_os_signal_wait(&test_sig, ms == UINT64_MAX ? UINT64_MAX : start + ms);
    *elapsed = tpp_os_now_ms() - start;
    return rc;
}

/** Checks that the signal functions refuse a null or zeroed signal without crashing. */
static void bad_arguments(void) {
    tpp_os_signal zeroed = {0u};
    test_check(tpp_os_signal_wait(NULL, 5u) == TPP_LINK_E_INVALID_ARGUMENT,
               "wait on NULL: INVALID_ARGUMENT", 0u);
    tpp_os_signal_deinit(&zeroed);
    tpp_os_signal_deinit(NULL);
    tpp_os_signal_wake(&zeroed);
    tpp_os_signal_wake(NULL);
    test_check(tpp_os_signal_wait(&zeroed, 5u) == TPP_LINK_E_BAD_STATE,
               "wait on a zeroed signal: BAD_STATE", 0u);
    test_check(tpp_os_signal_init(NULL) == TPP_LINK_E_IO, "init on NULL: IO", 0u);
    tpp_os_signal other;
    test_check(tpp_os_signal_init(&other) == TPP_LINK_OK, "a second signal: init OK", 0u);
    tpp_os_signal_wake(&other);
    test_check(tpp_os_signal_wait(&other, 0u) == 1,
               "its kept wake is its own (not test_sig's)", 0u);
    tpp_os_signal_deinit(&other);
    uint32_t sum = 0u;
    for (unsigned i = 0u; i < sizeof other.bytes; i++) {
        sum += other.bytes[i];
    }
    tpp_os_signal_deinit(&other);
    test_check(sum == 0u && tpp_os_signal_wait(&other, 5u) == TPP_LINK_E_BAD_STATE,
               "deinit zeroes the signal; twice is harmless", sum);
}

void test_os(void) {
    uint64_t el = 0u;
    const uint64_t slack = test_slack_ms();
    int32_t rc = wait_for(50u, &el);
    test_check(rc == 0 && el >= 50u && el <= 50u + slack,
               "wait times out at its time (ms)", el);
    rc = tpp_os_signal_wait(&test_sig, tpp_os_now_ms() - 1u);
    test_check(rc == 0, "a time already past: 0", (uint64_t)rc);
    rc = wait_for(0u, &el);
    test_check(rc == 0 && el <= slack, "a wait until now: 0 at once (ms)", el);
    rc = tpp_os_signal_wait(&test_sig, 0u);
    test_check(rc == 0, "until 0: 0 at once", (uint64_t)rc);
    bad_arguments();

    test_helper_run(job_sleep_then_wake);
    rc = wait_for(1000u, &el);
    test_check(rc == 1 && el >= 19u && el <= 20u + slack,
               "a wake from another thread ends the wait (ms)", el);
    test_helper_run(job_sleep_then_wake);
    rc = wait_for(UINT64_MAX, &el);
    test_check(rc == 1 && el >= 19u && el <= 20u + slack,
               "a wake ends a wait for ever (ms)", el);

    k_timer_init(&timer, hook_refuse_then_wake, NULL);
    k_timer_start(&timer, K_MSEC(20), K_NO_WAIT);
    rc = wait_for(1000u, &el);
    test_check(rc == 1 && el >= 19u && el <= 20u + slack,
               "wake_from_isr from a timer interrupt ends the wait (ms)", el);
    test_check(isr_wait_rc == TPP_LINK_E_BAD_STATE, "wait in an interrupt: BAD_STATE",
               (uint64_t)(int64_t)isr_wait_rc);
    test_check(isr_init_rc == TPP_LINK_E_IO, "init in an interrupt: IO",
               (uint64_t)(int64_t)isr_init_rc);

    tpp_os_signal_wake(&test_sig);
    rc = wait_for(1000u, &el);
    test_check(rc == 1 && el <= slack, "a wake before the wait is kept (ms)", el);
    tpp_os_signal_wake(&test_sig);
    tpp_os_signal_wake(&test_sig);
    rc = wait_for(1000u, &el);
    const int32_t again = wait_for(20u, &el);
    test_check(rc == 1 && again == 0, "wakes coalesce: the second wait times out",
               (uint64_t)again);

    k_timer_init(&timer, hook_wake, NULL);
    k_timer_start(&timer, K_MSEC(5), K_NO_WAIT);
    k_sleep(K_MSEC(15)); /* the interrupt comes while nobody waits on the signal */
    rc = wait_for(1000u, &el);
    test_check(rc == 1 && el <= slack,
               "a wake from an interrupt before the wait is kept (ms)", el);
}
