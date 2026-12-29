// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/platforms/os/freertos/qemu/board.h
 * The machine mps2-an385 as the test sees it: UART0 for output, timer 0 as the interrupt source, semihosting to end the run with a status.
 * @ingroup link_os */
#ifndef TPP_FREERTOS_QEMU_BOARD_H_
#define TPP_FREERTOS_QEMU_BOARD_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** What the timer interrupt runs: in the interrupt, at a priority from which FromISR calls are allowed. */
typedef void (*board_isr_fn)(void);

/** Enables UART0 and the interrupt of timer 0 at a priority that may call the kernel. Once, before the scheduler. */
void board_init(void);

/** Writes a NUL-terminated string to UART0. Any context. */
void board_puts(const char *s);

/** Writes v in decimal to UART0. Any context. */
void board_put_u64(uint64_t v);

/** Ends the run: QEMU exits with this status (semihosting SYS_EXIT_EXTENDED). Never returns. */
void board_exit(int status) __attribute__((noreturn));

/** Starts timer 0: hook runs in the interrupt after ms milliseconds, once or (periodic) every ms. */
void board_timer_start(uint32_t ms, int periodic, board_isr_fn hook);

/** Stops timer 0 (also from its hook). No more interrupts. */
void board_timer_stop(void);

/** Starts timer 1 as a free-running counter of the clock of the CPU (25 MHz): no interrupt, no use of the kernel's tick. It wraps after 2^32 counts, about 171 s. */
void board_counter_start(void);

/** The counts that timer 1 has made since board_counter_start, modulo 2^32: an independent clock for the checks of the kernel's. Any context. */
uint32_t board_counter_ticks(void);

#ifdef __cplusplus
}
#endif

#endif /* TPP_FREERTOS_QEMU_BOARD_H_ */
