// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/os/freertos/qemu/test_clock.c The clock across the wrap of the
 * 32-bit tick counter: the kernel starts a little below a wrap
 * (configINITIAL_TICK_COUNT), the test waits across it. @ingroup link_os */
#include "FreeRTOS.h"
#include "task.h"
#include "test.h"

#if configTICK_RATE_HZ != 1000u
#error "this test counts ticks as milliseconds"
#endif

/** One wait of ms milliseconds on test_sig that nobody wakes: the clock before and after,
 * and what the wait returned. @param ms the milliseconds to wait @param until receives
 * the time the wait was given @param rc receives what the wait returned @return the clock
 * after the wait */
static uint64_t timed_wait(uint32_t ms, uint64_t *until, int32_t *rc) {
    const uint64_t start = tpp_os_now_ms();
    *until = start + ms;
    *rc = tpp_os_signal_wait(&test_sig, *until);
    return tpp_os_now_ms();
}

void test_clock(void) {
    /* The tick count at which the counter wraps (2^32) or its top bit turns (2^31),
     * whichever comes first after the start. */
    const uint64_t boundary = (uint64_t)(TPP_TEST_INITIAL_TICK | 0x7FFFFFFFu) + 1u;
    const uint64_t first = tpp_os_now_ms();
    uint64_t last = first, until = 0u;
    uint32_t bad_waits = 0u, bad_steps = 0u, calls = 0u;
    int saw_before = 0, saw_after = 0;
    test_check(first >= TPP_TEST_INITIAL_TICK && first - TPP_TEST_INITIAL_TICK < 50u,
               "clock at boot is the initial tick count", first);
    while (last <
           first +
               400u) { /* about 65 short waits: some end on each side of the boundary */
        int32_t rc = 99;
        const uint64_t after = timed_wait(3u + (calls * 5u) % 7u, &until, &rc);
        calls++;
        bad_waits += (rc == 0 && after >= until && after <= until + 2u) ? 0u : 1u;
        bad_steps += (after >= last && after - last <= 12u)
                         ? 0u
                         : 1u; /* never back, never a jump */
        saw_before += after < boundary;
        saw_after += after >= boundary;
        last = after;
    }
    test_check(saw_before > 0 && saw_after > 0, "waits ended on both sides of the wrap",
               (uint64_t)saw_after);
    test_check(bad_waits == 0u,
               "every wait ended at its tick, across the wrap (late waits)", bad_waits);
    test_check(bad_steps == 0u, "the clock never goes back and never jumps (bad steps)",
               bad_steps);
    test_check(last - first >= 400u && last - first <= 412u,
               "400 ms of waits are 400 ms of clock", last - first);
    test_check(last >= boundary + 50u,
               "the 64-bit clock is past the boundary and still counts on (ms)", last);
}
