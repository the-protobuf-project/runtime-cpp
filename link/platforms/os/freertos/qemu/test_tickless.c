// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/os/freertos/qemu/test_tickless.c The clock through the sleeps of
   tickless idle (api.md section 7.1, "The clock through sleep"): the waits of the OS port
   compared with timer 1 of the board, a free-running counter that does not depend on the
   kernel's tick. In the second configuration (TPP_TEST_TICKLESS 1,
   configUSE_TICKLESS_IDLE 1) the idle task stops the tick for these waits and sleeps; the
   kernel's count is then given back by the port after each sleep, and tpp_os_now_ms must
   still agree with the counter. In the first configuration the same checks run with the
   tick on. @ingroup link_os */
#include "FreeRTOS.h"
#include "board.h"
#include "task.h"
#include "test.h"

#if configTICK_RATE_HZ != 1000u
#error "this test counts ticks as milliseconds"
#endif

/* Counted by the hooks of FreeRTOSConfig.h. */
volatile uint32_t tpp_test_tick_interrupts;
volatile uint32_t tpp_test_suppressed_sleeps;

/** The counts of the board's timer 1 in milliseconds (25000 counts each at 25 MHz). */
#define COUNTS_PER_MS (configCPU_CLOCK_HZ / 1000u)

/** The milliseconds of the free-running counter since the count start (a wrap of 32 bits
 * is not reached: the test is short). @param start the count at the start @return the
 * milliseconds */
static uint64_t counter_ms(uint32_t start) {
    return (uint64_t)((uint32_t)(board_counter_ticks() - start) / COUNTS_PER_MS);
}

/** The absolute difference. @param a one value @param b the other @return how far apart
 * they are */
static uint64_t distance(uint64_t a, uint64_t b) {
    return a > b ? a - b : b - a;
}

/** An interrupt that ends the sleep: wakes the waiting task. */
static void hook_wake(void) {
    tpp_os_signal_wake_from_isr(&test_sig);
}

void test_tickless(void) {
    board_counter_start();
    const uint32_t hw0 = board_counter_ticks();
    const uint64_t os0 = tpp_os_now_ms();
    const uint32_t irq0 = tpp_test_tick_interrupts, sleeps0 = tpp_test_suppressed_sleeps;
    uint32_t bad_waits = 0u;
    uint64_t worst = 0u;
    for (uint32_t i = 0u; i < 5u; i++) { /* five waits of 200 ms with nothing else to run:
                                            the idle task has the time */
        const uint64_t until = tpp_os_now_ms() + 200u;
        const int32_t rc = tpp_os_signal_wait(&test_sig, until);
        const uint64_t now = tpp_os_now_ms();
        const uint64_t off = distance(
            now - os0,
            counter_ms(hw0)); /* the kernel-derived clock against the independent one */
        worst = off > worst ? off : worst;
        bad_waits +=
            (rc == 0 && now >= until && now <= until + 2u && off <= 2u) ? 0u : 1u;
    }
    const uint64_t os_ms = tpp_os_now_ms() - os0;
    const uint64_t hw_ms = counter_ms(hw0);
    test_check(bad_waits == 0u,
               "five waits of 200 ms end at their time, by the clock and by the counter "
               "(bad waits)",
               bad_waits);
    test_check(worst <= 2u,
               "the clock and the independent counter differ by at most 2 ms (worst, ms)",
               worst);
    test_check(os_ms >= 1000u && distance(os_ms, hw_ms) <= 2u,
               "1000 ms of waits: the clock and the counter agree (clock ms)", os_ms);

    /* An interrupt ends a long wait early, during a suppressed sleep: the clock has the
     * time of the interrupt, not the end of the block. */
    const uint32_t hw1 = board_counter_ticks();
    const uint64_t os1 = tpp_os_now_ms();
    board_timer_start(150u, 0, hook_wake);
    const int32_t rc = tpp_os_signal_wait(&test_sig, os1 + 1000u);
    const uint64_t os_early = tpp_os_now_ms() - os1, hw_early = counter_ms(hw1);
    test_check(
        rc == 1 && hw_early >= 149u && hw_early <= 152u,
        "a wake from an interrupt ends a 1000 ms wait at 150 ms by the counter (ms)",
        hw_early);
    test_check(distance(os_early, hw_early) <= 2u,
               "and the clock agrees with the counter (clock ms)", os_early);

    const uint64_t total = tpp_os_now_ms() - os0;
    const uint32_t irqs = tpp_test_tick_interrupts - irq0,
                   sleeps = tpp_test_suppressed_sleeps - sleeps0;
    board_puts("tick interrupts handled: ");
    board_put_u64(irqs);
    board_puts(" in ");
    board_put_u64(total);
    board_puts(" ms; sleeps with the tick stopped: ");
    board_put_u64(sleeps);
    board_puts("\n");
#if configUSE_TICKLESS_IDLE
    test_check(
        sleeps >= 6u,
        "tickless idle: the idle task slept with the tick stopped in each wait (sleeps)",
        sleeps);
    test_check(
        irqs * 4u < total,
        "tickless idle: fewer than one clock interrupt in four milliseconds (interrupts)",
        irqs);
#else
    test_check(sleeps == 0u, "tick on: no sleep with the tick stopped (sleeps)", sleeps);
#endif
}
