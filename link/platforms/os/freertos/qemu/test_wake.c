// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/os/freertos/qemu/test_wake.c tpp_link_conn_wake from an interrupt
   (api.md section 7.2): a conn with the wake hooks of the memory driver over test_sig,
   woken by timer 0. WRITTEN FOR QEMU, NOT RUN (the lead runs verify-boards.sh): the lines
   to look for are "wake isr" and "wake loop" in the output of run.sh, in each of its four
   runs. A kernel assert in a handler (the plain notification call, which the port must
   not make there) ends the run with status 97 at tpp_test_assert_failed. @ingroup link_os
 */
#include "FreeRTOS.h"
#include "board.h"
#include "link/drivers/conn/conn.h"
#include "link/drivers/memory/wait.h"
#include "task.h"
#include "test.h"
#include "tpp/link/codes.h"

#define LOOP_EVENTS 200u  ///< interrupts of the loop: one every millisecond
#define LOOP_BOUND_MS \
    50u  ///< no wait of the loop may run longer: a lost wake would make it wait its whole
         ///< 500 ms

static tpp_link_conn conn;  ///< The conn of the test.
/// The flag of the application: the interrupts of the loop so far.
static volatile uint32_t events;
/// What tpp_link_conn_wake returned in the handler; 99 until it ran.
static volatile int32_t isr_rc = 99;

/** The conn of the test: no link, only the hooks of the memory driver and the signal of
 * the main task in the slot. */
static void make_conn(void) {
    conn.struct_size = (uint32_t)sizeof conn;
    conn.abi_version = TPP_LINK_ABI_VERSION;
    ((tpp_memory_state *)(void *)conn.slot.bytes)->wake = &test_sig;
    tpp_link_conn_hook(&conn, &tpp_memory_hooks);
}

/** In the handler: the call of the application, the one that must be right in an
 * interrupt. */
static void hook_wake(void) {
    isr_rc = tpp_link_conn_wake(&conn);
}

/** In the handler: the flag of the application, then the wake (a periodic timer: the loop
 * below). */
static void hook_flag_and_wake(void) {
    events++;
    isr_rc = tpp_link_conn_wake(&conn);
}

/** The milliseconds that tpp_link_conn_wait took until ms from now; *rc is its result.
 * @param ms the milliseconds to wait @param rc receives what the wait returned @return
 * the milliseconds it took */
static uint64_t wait_for(uint64_t ms, int32_t *rc) {
    const uint64_t start = tpp_os_now_ms();
    *rc = tpp_link_conn_wait(&conn, start + ms);
    return tpp_os_now_ms() - start;
}

/** The loop of an application: look at the flag, work for a time that moves with the
 * round, and wait only when nothing is new; the interrupt lands at every point of it.
 * @return the longest wait in milliseconds, or 0xFFFFFFFF when a wait failed or ran its
 * whole time */
static uint32_t loop_longest_wait(void) {
    uint32_t handled = 0u, longest = 0u;
    while (handled < LOOP_EVENTS) {
        const uint32_t seen = events;
        if (seen == handled) {
            int32_t rc;
            const uint32_t took = (uint32_t)wait_for(500u, &rc);
            longest = took > longest ? took : longest;
            if (rc != TPP_LINK_OK || took >= 500u) {
                break;
            }
            continue;
        }
        handled = seen;
        for (volatile uint32_t i = 0u; i < (handled * 37u) % 3000u;
             i++) { /* the work: its length changes from round to round */
        }
    }
    return handled < LOOP_EVENTS ? 0xFFFFFFFFu : longest;
}

void test_wake(void) {
    int32_t rc = 99;
    make_conn();
    test_check(tpp_link_conn_wake(&conn) == TPP_LINK_OK,
               "wake isr: a wake from the task: OK", 0u);
    uint64_t el = wait_for(1000u, &rc);
    test_check(rc == TPP_LINK_OK && el <= 2u,
               "wake isr: the wait after a task's wake returns at once (ms)", el);

    board_timer_start(5u, 0, hook_wake);
    vTaskDelay(15); /* the interrupt comes while nobody waits */
    el = wait_for(1000u, &rc);
    test_check(isr_rc == TPP_LINK_OK && rc == TPP_LINK_OK && el <= 2u,
               "wake isr: a wake from an interrupt before the wait is kept (ms)", el);
    el = wait_for(20u, &rc);
    test_check(rc == TPP_LINK_OK && el >= 19u,
               "wake isr: one wake ended one wait, the next one sleeps its time (ms)",
               el);

    isr_rc = 99;
    board_timer_start(20u, 0, hook_wake);
    el = wait_for(1000u, &rc);
    test_check(isr_rc == TPP_LINK_OK && rc == TPP_LINK_OK && el >= 19u && el <= 22u,
               "wake isr: a wake from an interrupt ends the wait within 2 ms (ms)", el);

    events = 0u;
    board_timer_start(1u, 1, hook_flag_and_wake);
    const uint32_t longest = loop_longest_wait();
    board_timer_stop();
    test_check(longest <= LOOP_BOUND_MS,
               "wake loop: 200 interrupts at every point of the loop, no wait ran long "
               "(longest, ms)",
               longest);
    (void)tpp_os_signal_wait(&test_sig,
                             0u); /* take a wake that is still kept, for the next test */
}
