// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/platforms/os/freertos/ticks_probe.c The widening of the tick count of plain FreeRTOS (ticks.h) over a fake tick source, for ticks_test.cc: the test sets the 32-bit count, the probe widens it. @ingroup link_os */
#include "link/platforms/os/freertos/ticks_probe.h"
#include "link/platforms/os/freertos/ticks.h"

#include <stdint.h>

static tpp_os_ticks state;      ///< the widening under test
static uint32_t fake_ticks;     ///< the tick count that the fake kernel returns
static uint32_t later_ticks;    ///< the count that another caller sees (see tpp_ticks_probe_widen_overtaken)
static int other_call;          ///< nonzero: the next read lets another caller widen later_ticks before it returns

/** The fake kernel: the count that the test set. With other_call, the count is read, and then another task or an interrupt handler runs a whole widening of a later count. @return the count that the test set */
static uint32_t fake_read(void) {
    const uint32_t seen = fake_ticks;
    if (other_call != 0) {
        other_call = 0;
        fake_ticks = later_ticks;
        (void)tpp_os_ticks_widen(&state, fake_read);
    }
    return seen;
}

void tpp_ticks_probe_reset(void) {
    atomic_store(&state.half_periods, 0u);
    other_call = 0;
}

uint64_t tpp_ticks_probe_widen(uint32_t ticks) {
    fake_ticks = ticks;
    return tpp_os_ticks_widen(&state, fake_read);
}

uint64_t tpp_ticks_probe_widen_overtaken(uint32_t ticks, uint32_t later) {
    fake_ticks = ticks;
    later_ticks = later;
    other_call = 1;
    return tpp_os_ticks_widen(&state, fake_read);
}

uint64_t tpp_ticks_probe_ms(uint64_t ticks, uint32_t hz) {
    return tpp_os_ticks_to_ms(ticks, hz);
}
