// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/os/freertos/qemu/test_os.c The OS port on the kernel: a wait ends
 * at its tick, a wake from a task or an interrupt ends it, a wake that came first is
 * kept. @ingroup link_os */
#include "FreeRTOS.h"
#include "board.h"
#include "task.h"
#include "test.h"
#include "tpp/link/codes.h"

/// What a wait in the interrupt returned; 99 until it ran.
static volatile int32_t isr_wait_rc = 99;
/// What a wait of the helper task returned; 99 until it ran.
static volatile int32_t foreign_rc = 99;

/** The tick hook of the test: wakes the test signal from an interrupt. */
static void hook_wake(void) {
    tpp_os_signal_wake_from_isr(&test_sig);
}

/** In the interrupt: a wait there is refused; then the wake that the test is waiting for.
 */
static void hook_wait_then_wake(void) {
    isr_wait_rc = tpp_os_signal_wait(&test_sig, 0u);
    tpp_os_signal_wake_from_isr(&test_sig);
}

/** A job of another task: waits 20 ticks, then wakes the test signal. */
static void job_delay_then_wake(void) {
    vTaskDelay(20);
    tpp_os_signal_wake(&test_sig);
}

/** The helper is not the task that owns test_sig: a job that waits on it from there. */
static void job_foreign_wait(void) {
    foreign_rc = tpp_os_signal_wait(&test_sig, tpp_os_now_ms() + 5u);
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

void test_os(void) {
    uint64_t el = 0u;
    int32_t rc = wait_for(50u, &el);
    test_check(rc == 0 && el >= 50u && el <= 51u, "wait times out at the right tick (ms)",
               el);
    rc = tpp_os_signal_wait(&test_sig, tpp_os_now_ms() - 1u);
    test_check(rc == 0, "a time already past: 0", (uint64_t)rc);
    rc = wait_for(0u, &el);
    test_check(rc == 0 && el <= 1u, "a wait until now: 0 at once (ms)", el);
    rc = tpp_os_signal_wait(&test_sig, 0u);
    test_check(rc == 0, "until 0: 0 at once", (uint64_t)rc);
    test_check(tpp_os_signal_wait(NULL, 5u) == TPP_LINK_E_INVALID_ARGUMENT,
               "wait on NULL: INVALID_ARGUMENT", 0u);
    tpp_os_signal zeroed = {0u};
    tpp_os_signal_deinit(&zeroed);
    tpp_os_signal_wake(&zeroed);
    tpp_os_signal_wake(NULL);
    test_check(tpp_os_signal_wait(&zeroed, 5u) == TPP_LINK_E_BAD_STATE,
               "wait on a zeroed signal: BAD_STATE", 0u);
    test_helper_run(job_foreign_wait);
    test_check(foreign_rc == TPP_LINK_E_BAD_STATE,
               "wait from a task that is not the owner: BAD_STATE",
               (uint64_t)(int64_t)foreign_rc);

    test_helper_run(job_delay_then_wake);
    rc = wait_for(1000u, &el);
    test_check(rc == 1 && el >= 19u && el <= 22u,
               "a wake from another task ends the wait (ms)", el);
    test_helper_run(job_delay_then_wake);
    rc = wait_for(UINT64_MAX, &el);
    test_check(rc == 1 && el >= 19u && el <= 22u, "a wake ends a wait for ever (ms)", el);

    board_timer_start(20u, 0, hook_wait_then_wake);
    rc = wait_for(1000u, &el);
    test_check(rc == 1 && el >= 19u && el <= 22u,
               "wake_from_isr from a timer interrupt ends the wait (ms)", el);
    test_check(isr_wait_rc == TPP_LINK_E_BAD_STATE, "wait in an interrupt: BAD_STATE",
               (uint64_t)(int64_t)isr_wait_rc);

    tpp_os_signal_wake(&test_sig);
    rc = wait_for(1000u, &el);
    test_check(rc == 1 && el <= 1u, "a wake before the wait is kept (ms)", el);
    tpp_os_signal_wake(&test_sig);
    tpp_os_signal_wake(&test_sig);
    rc = wait_for(1000u, &el);
    const int32_t again = wait_for(20u, &el);
    test_check(rc == 1 && again == 0, "wakes coalesce: the second wait times out",
               (uint64_t)again);

    board_timer_start(5u, 0, hook_wake);
    vTaskDelay(15); /* the interrupt comes while nobody waits on the signal */
    rc = wait_for(1000u, &el);
    test_check(rc == 1 && el <= 1u,
               "a wake from an interrupt before the wait is kept (ms)", el);
}
