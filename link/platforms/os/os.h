// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/os/os.h
 * The operating system port of the platform layer (api.md section 7.1): a clock and a
 * signal, nothing else. One source per OS (os/posix/os.c, os/freertos/os.c), chosen by
 * the build; there is no table of function pointers. The signal is how a task sleeps
 * until bytes may be there or a time has come, and how another task or an interrupt wakes
 * it. All state is caller storage.
 * @ingroup link_os */
#ifndef TPP_LINK_PLATFORMS_OS_OS_H_
#define TPP_LINK_PLATFORMS_OS_OS_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Bytes of caller storage of a signal; each port static-asserts that its state fits. */
#define TPP_OS_SIGNAL_BYTES 64u

/** The storage of one signal: raw bytes aligned for a 64-bit integer or a pointer. A
 * zeroed signal is empty. */
typedef union tpp_os_signal {
    uint64_t align_;                     ///< Only for the alignment.
    void *align_ptr_;                    ///< Only for the alignment.
    uint8_t bytes[TPP_OS_SIGNAL_BYTES];  ///< The port's state.
} tpp_os_signal;

/**
 * Milliseconds from an unspecified start, monotonic. Any task or interrupt; never blocks.
 * It counts through a sleep that keeps RAM (tickless idle, light sleep) and does not fall
 * behind while interrupts are masked; a sleep that loses RAM starts it again, which is a
 * restart. What each port reads, and what shows that it keeps this, is in api.md
 * section 7.1 (The clock through sleep) and in link/platforms/ports.md.
 * @return the milliseconds
 */
uint64_t tpp_os_now_ms(void);

/** Makes a signal that nobody has woken. One task, before any other call on s. OK, or IO
 * when the OS refuses (nothing is left open). @param s the storage of the signal @return
 * TPP_LINK_OK, or TPP_LINK_E_IO */
int32_t tpp_os_signal_init(tpp_os_signal *s);

/** Releases what init took. Nobody waits or wakes any more. Harmless on a zeroed signal,
 * on a NULL and twice; the signal is then zeroed. @param s the signal */
void tpp_os_signal_deinit(tpp_os_signal *s);

/**
 * Blocks the calling task, the one waiter of s, until the signal is woken or
 * tpp_os_now_ms() >= until_ms (UINT64_MAX: for ever; a time already past: 0 at once).
 * Returns 1 when woken, 0 when the time came, BAD_STATE in an interrupt or on a signal
 * that was never initialised, INVALID_ARGUMENT for a NULL. A wake that found nobody
 * waiting is kept, so the next wait returns 1 at once; wakes coalesce; 1 may be spurious,
 * so the caller re-checks. What was written before a wake is visible after the wait it
 * ends.
 * @param s the signal @param until_ms the time of tpp_os_now_ms() to wait until @return 1
 * when woken, 0 when the time came, or an error code as above
 */
int32_t tpp_os_signal_wait(tpp_os_signal *s, uint64_t until_ms);

/**
 * Wakes the waiter, or the next wait. Any task and any interrupt handler (api.md
 * section 7.2: the call that tpp_link_conn_wake makes); never blocks, allocates nothing
 * and takes no lock beyond the kernel's own critical section; harmless on a NULL or an
 * uninitialised signal. The FreeRTOS port tests for an interrupt and takes the FromISR
 * call and the yield then; the posix port writes one byte to a pipe, which is also safe
 * in a signal handler; the Zephyr port gives a semaphore.
 * @param s the signal
 */
void tpp_os_signal_wake(tpp_os_signal *s);

/** The wake for an interrupt handler: the same as tpp_os_signal_wake, which is right in a
 * handler too, and kept for code that says where it runs. @param s the signal */
void tpp_os_signal_wake_from_isr(tpp_os_signal *s);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_PLATFORMS_OS_OS_H_ */
