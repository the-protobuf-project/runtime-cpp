// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/os/zephyr/qemu/src/test_clock.c The clock and the timed waits:
 * k_uptime_get is monotonic, never jumps, and a wait that nobody wakes ends at its time
 * (within the tick of the kernel). @ingroup link_os */
#include <zephyr/kernel.h>

#include "test.h"

/** One wait of ms milliseconds on test_sig that nobody wakes: the clock after it, and
 * what the wait returned. @param ms the milliseconds to wait @param until receives the
 * time the wait was given @param rc receives what the wait returned @return the clock
 * after the wait */
static uint64_t timed_wait(uint32_t ms, uint64_t *until, int32_t *rc) {
    *until = tpp_os_now_ms() + ms;
    *rc = tpp_os_signal_wait(&test_sig, *until);
    return tpp_os_now_ms();
}

void test_clock(void) {
    const uint64_t first = tpp_os_now_ms();
    uint64_t last = first, until = 0u;
    uint32_t bad_waits = 0u, bad_steps = 0u, calls = 0u;
    test_check(
        first == (uint64_t)k_uptime_get() || first + 1u == (uint64_t)k_uptime_get(),
        "the clock is the uptime of the kernel in milliseconds", first);
    while (last < first + 400u) { /* about 65 short waits */
        int32_t rc = 99;
        const uint64_t after = timed_wait(3u + (calls * 5u) % 7u, &until, &rc);
        calls++;
        bad_waits +=
            (rc == 0 && after >= until && after <= until + test_slack_ms()) ? 0u : 1u;
        bad_steps += (after >= last && after - last <= 12u + test_slack_ms())
                         ? 0u
                         : 1u; /* never back, never a jump */
        last = after;
    }
    test_check(bad_waits == 0u, "every wait ended at its time (late or early waits)",
               bad_waits);
    test_check(bad_steps == 0u, "the clock never goes back and never jumps (bad steps)",
               bad_steps);
    test_check(last - first >= 400u && last - first <= 412u + test_slack_ms(),
               "400 ms of waits are 400 ms of clock", last - first);
}
