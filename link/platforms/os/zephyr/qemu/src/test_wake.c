// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/os/zephyr/qemu/src/test_wake.c tpp_link_conn_wake from an
   interrupt (api.md section 7.2): a conn with the wake hooks of the memory driver over
   test_sig, woken by kernel timers (their handlers run in the interrupt of the system
   clock). WRITTEN FOR QEMU, NOT RUN (the lead runs verify-boards.sh): the lines to look
   for are "wake isr" and "wake loop" in the output of run.sh, in each of its two runs
   (1000 and 32768 ticks per second). A kernel assertion in a handler ends the run with
   status 97 (assert_post_action in main.c). @ingroup link_os */
#include <zephyr/kernel.h>

#include "link/drivers/conn/conn.h"
#include "link/drivers/memory/wait.h"
#include "test.h"
#include "tpp/link/codes.h"

#define LOOP_EVENTS 200u  ///< interrupts of the loop: one every millisecond
#define LOOP_BOUND_MS \
    50u  ///< no wait of the loop may run longer: a lost wake would make it wait its whole
         ///< 500 ms

static tpp_link_conn conn;    ///< The conn of the test.
static struct k_timer timer;  ///< The kernel timer whose handler wakes the conn.
/// The flag of the application: the interrupts of the loop so far.
static volatile uint32_t events;
/// What tpp_link_conn_wake returned in the handler; 99 until it ran.
static volatile int32_t isr_rc = 99;

/** The conn of the test: no link, only the hooks of the memory driver and the signal of
 * the main thread in the slot. */
static void make_conn(void) {
    conn.struct_size = (uint32_t)sizeof conn;
    conn.abi_version = TPP_LINK_ABI_VERSION;
    ((tpp_memory_state *)(void *)conn.slot.bytes)->wake = &test_sig;
    tpp_link_conn_hook(&conn, &tpp_memory_hooks);
}

/** In the handler: the call of the application, the one that must be right in an
 * interrupt. @param t the timer (not used) */
static void hook_wake(struct k_timer *t) {
    (void)t;
    isr_rc = tpp_link_conn_wake(&conn);
}

/** In the handler: the flag of the application, then the wake (a periodic timer: the loop
 * below). @param t the timer (not used) */
static void hook_flag_and_wake(struct k_timer *t) {
    (void)t;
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
    const uint64_t slack = test_slack_ms();
    make_conn();
    test_check(tpp_link_conn_wake(&conn) == TPP_LINK_OK,
               "wake isr: a wake from the thread: OK", 0u);
    uint64_t el = wait_for(1000u, &rc);
    test_check(rc == TPP_LINK_OK && el <= slack,
               "wake isr: the wait after a thread's wake returns at once (ms)", el);

    k_timer_init(&timer, hook_wake, NULL);
    k_timer_start(&timer, K_MSEC(5), K_NO_WAIT);
    k_sleep(K_MSEC(15)); /* the interrupt comes while nobody waits */
    el = wait_for(1000u, &rc);
    test_check(isr_rc == TPP_LINK_OK && rc == TPP_LINK_OK && el <= slack,
               "wake isr: a wake from an interrupt before the wait is kept (ms)", el);
    el = wait_for(20u, &rc);
    test_check(rc == TPP_LINK_OK && el >= 19u,
               "wake isr: one wake ended one wait, the next one sleeps its time (ms)",
               el);

    isr_rc = 99;
    k_timer_start(&timer, K_MSEC(20), K_NO_WAIT);
    el = wait_for(1000u, &rc);
    test_check(
        isr_rc == TPP_LINK_OK && rc == TPP_LINK_OK && el >= 19u && el <= 20u + slack,
        "wake isr: a wake from an interrupt ends the wait within a tick (ms)", el);

    events = 0u;
    k_timer_init(&timer, hook_flag_and_wake, NULL);
    k_timer_start(&timer, K_MSEC(1), K_MSEC(1));
    const uint32_t longest = loop_longest_wait();
    k_timer_stop(&timer);
    test_check(longest <= LOOP_BOUND_MS,
               "wake loop: 200 interrupts at every point of the loop, no wait ran long "
               "(longest, ms)",
               longest);
    (void)tpp_os_signal_wait(&test_sig, 0u); /* take a wake that is still kept */
}
