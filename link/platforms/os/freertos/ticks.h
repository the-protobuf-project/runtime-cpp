// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/os/freertos/ticks.h
 * The clock of plain FreeRTOS (api.md section 7.1): the 32-bit tick count of the kernel
 * widened to 64 bits, and the conversion of ticks to milliseconds. It is a header with no
 * kernel call in it: os.c gives it the tick count, and a host test gives it a fake one,
 * across the wrap of the 32 bits. ESP-IDF and the Pico SDK do not use it: they read a
 * hardware counter (flavour.h).
 * @ingroup link_os */
#ifndef TPP_PLATFORMS_OS_FREERTOS_TICKS_H_
#define TPP_PLATFORMS_OS_FREERTOS_TICKS_H_

#include <stdatomic.h>
#include <stdint.h>

/**
 * The state of the widening: the number of half-periods of the tick counter (2^31 ticks
 * each) seen so far. It is zero at the start; its parity follows the top bit of the tick
 * count. It is the only state, one atomic word, and a task, an interrupt handler and the
 * other core may all call tpp_os_ticks_widen.
 */
typedef struct tpp_os_ticks {
    atomic_uint half_periods; /**< Half-periods seen so far. */
} tpp_os_ticks;

/**
 * The tick count as 64 bits; read returns the 32 bits of the kernel's count (a task or an
 * interrupt version of the call). The word is read before read is called, so it is never
 * ahead of the tick count: a parity that differs from the top bit of the tick count means
 * that a half-period began since the last call, and the call that sees it publishes it (a
 * call that loses the race means that another call did). Read after the tick count, the
 * word could be ahead of it and the half-period would be counted twice. The result is
 * exact when the calls are less than 2^31 ticks apart: a gap of 2^31 or more ticks
 * without any call loses whole half-periods and is not detected. os.c waits in blocks of
 * 2^30 ticks at most, so that every wait makes a call in time.
 * @param s the state of the widening @param read the call that reads the kernel's 32-bit
 * count @return the 64-bit tick count
 */
static inline uint64_t tpp_os_ticks_widen(tpp_os_ticks *s, uint32_t (*read)(void)) {
    unsigned h = atomic_load_explicit(&s->half_periods, memory_order_acquire);
    const uint32_t t = read();
    if (((h ^ (t >> 31)) & 1u) != 0u) {
        unsigned seen = h;
        h++;
        (void)atomic_compare_exchange_strong_explicit(
            &s->half_periods, &seen, h, memory_order_acq_rel, memory_order_acquire);
    }
    return ((uint64_t)h << 31) | (uint64_t)(t & 0x7FFFFFFFu);
}

/** The milliseconds of a 64-bit tick count at hz ticks per second (hz >= 1): whole
 * seconds first, so that nothing overflows below 2^54 ticks. Rounds down. @param ticks
 * the 64-bit count @param hz the ticks per second @return the milliseconds */
static inline uint64_t tpp_os_ticks_to_ms(uint64_t ticks, uint32_t hz) {
    return ticks / hz * 1000u + ticks % hz * 1000u / hz;
}

#endif /* TPP_PLATFORMS_OS_FREERTOS_TICKS_H_ */
