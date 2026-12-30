// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/os/zephyr/os.c
 * The OS port of Zephyr: a clock and a signal (link/platforms/os/os.h). One source, no
 * heap, no table. The clock is k_uptime_get (milliseconds, 64 bits, never wraps); the
 * signal is a k_sem with a limit of one in the caller's storage, so that a wake that came
 * first is kept and wakes coalesce, as in the posix and FreeRTOS ports. k_sem_give is
 * callable from an interrupt, so the wake from an interrupt is the wake of a thread. Run
 * in QEMU (qemu_cortex_m3, link/platforms/os/zephyr/qemu); never on a nRF52840. What only
 * a board can confirm:
 *  1. The tick of a nRF52840 is the 32768 Hz of its RTC (CONFIG_SYS_CLOCK_TICKS_PER_SEC),
 * not a multiple of 1000: a wait ends at the first tick at or after its time and the
 * clock is the uptime rounded down to a millisecond, so a wait may end up to one
 * millisecond late. The QEMU test runs at 1000 Hz and at 32768 Hz (the system timer of
 * QEMU, not the RTC), so the rounding is shown; the RTC itself, and the cost of waking
 * from its interrupt, are not.
 *  2. A k_sem in memory that the caller owns is fine without CONFIG_USERSPACE (a thread
 * in user mode would need a kernel object); the port does not support it.
 *  3. With CONFIG_OBJ_CORE_SEM the init links the semaphore into a list and deinit
 * unlinks it (k_obj_core_unlink); that option has not been built.
 * @ingroup link_os */
#include <stddef.h>
#include <stdint.h>

#include <zephyr/kernel.h>

#include "link/platforms/os/os.h"
#include "tpp/link/codes.h"

/** The state of a signal: the semaphore and a mark that init was called, so that a zeroed
 * signal is told from a made one. */
typedef struct zephyr_signal {
    struct k_sem sem;  ///< the semaphore that a wake gives and a wait takes, limit 1
    uint32_t mark;     ///< SIGNAL_MARK once init made the signal, else 0
} zephyr_signal;

#define SIGNAL_MARK 0x5450534Eu  ///< The mark of a made signal: "TPSN".

TPP_LINK_STATIC_ASSERT(sizeof(zephyr_signal) <= TPP_OS_SIGNAL_BYTES,
                       "a k_sem and its mark fit the caller's storage");
TPP_LINK_STATIC_ASSERT(_Alignof(zephyr_signal) <= _Alignof(tpp_os_signal),
                       "and are aligned by the union");

/** The longest block of one wait, in ticks: far below what a timeout can hold, so that a
 * wait for ever is one block and a long one is a few. */
#define CHUNK_TICKS (1 << 30)

uint64_t tpp_os_now_ms(void) {
    return (uint64_t)k_uptime_get();
}

/** The state of s when init made it, else NULL. @param s the signal @return its state, or
 * NULL */
static zephyr_signal *made(tpp_os_signal *s) {
    zephyr_signal *z = (zephyr_signal *)(void *)s->bytes;
    return z->mark == SIGNAL_MARK ? z : NULL;
}

int32_t tpp_os_signal_init(tpp_os_signal *s) {
    if (s == NULL || k_is_in_isr()) {
        return TPP_LINK_E_IO; /* a signal belongs to a thread: an interrupt has none to
                                 wait */
    }
    zephyr_signal *z = (zephyr_signal *)(void *)s->bytes;
    z->mark = 0u;
    if (k_sem_init(&z->sem, 0u, 1u) !=
        0) { /* limit 1: a wake that finds nobody is kept, and wakes coalesce */
        return TPP_LINK_E_IO;
    }
    z->mark = SIGNAL_MARK;
    return TPP_LINK_OK;
}

void tpp_os_signal_deinit(tpp_os_signal *s) {
    if (s == NULL) {
        return;
    }
#ifdef CONFIG_OBJ_CORE_SEM
    zephyr_signal *z = made(s);
    if (z != NULL) {
        k_obj_core_unlink(K_OBJ_CORE(&z->sem));
    }
#endif
    for (size_t i = 0u; i < sizeof s->bytes; i++) {
        s->bytes[i] = 0u;
    }
}

/** The ticks that cover ms milliseconds, rounded up, at most one chunk. @param ms the
 * milliseconds @return the timeout of one block */
static k_timeout_t block_for(uint64_t ms) {
    const uint64_t ticks = k_ms_to_ticks_ceil64(ms);
    return K_TICKS(ticks > (uint64_t)CHUNK_TICKS ? (k_ticks_t)CHUNK_TICKS
                                                 : (k_ticks_t)ticks);
}

int32_t tpp_os_signal_wait(tpp_os_signal *s, uint64_t until_ms) {
    if (s == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    zephyr_signal *z = made(s);
    if (z == NULL || k_is_in_isr()) {
        return TPP_LINK_E_BAD_STATE;
    }
    for (;;) {
        const uint64_t now = tpp_os_now_ms();
        k_timeout_t block = K_FOREVER;
        if (until_ms != UINT64_MAX) {
            block = until_ms > now ? block_for(until_ms - now)
                                   : K_NO_WAIT; /* no wait: only look at a kept wake */
        }
        if (k_sem_take(&z->sem, block) == 0) {
            return 1;
        }
        if (until_ms != UINT64_MAX &&
            tpp_os_now_ms() >= until_ms) { /* the first tick of a block is short: block
                                              again until the time has come */
            return 0;
        }
    }
}

void tpp_os_signal_wake(tpp_os_signal *s) {
    zephyr_signal *z = s == NULL ? NULL : made(s);
    if (z != NULL) {
        k_sem_give(&z->sem); /* count stays at its limit of one: wakes coalesce */
    }
}

void tpp_os_signal_wake_from_isr(tpp_os_signal *s) {
    tpp_os_signal_wake(s); /* k_sem_give may be called from an interrupt */
}
