// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/uart/uart.h
 * The UART port (api.md section 7.1): the one small interface between the serial driver
 * and the vendor's serial HAL. The serial driver uses nothing else of the system, so a
 * port for another HAL (esp-idf, pico, zephyr) replaces stacks/uart/termios without a
 * change to the driver. A port is chosen by the build, as the sockets port is. The calls
 * never block (wait aside), allocate or keep a global; all state is in the caller's
 * tpp_uart. Results are TPP_LINK_OK or a negative TPP_LINK_E_* of tpp/link/codes.h; a
 * port that has an error number of its own (errno on a computer) keeps the last one for
 * tpp_uart_error.
 * @ingroup link_stacks */
#ifndef TPP_LINK_PLATFORMS_STACKS_UART_UART_H_
#define TPP_LINK_PLATFORMS_STACKS_UART_UART_H_

#include <stdint.h>

#include "link/platforms/os/os.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Bytes of caller storage of a UART; each port static-asserts that its state fits (a
 * conn's slot holds a driver's state, tx buffer fields and one of these). */
#define TPP_UART_BYTES 32u

/** The storage of one UART: raw bytes aligned for a 64-bit integer or a pointer. A zeroed
 * tpp_uart is closed. */
typedef union tpp_uart {
    uint64_t align_;                ///< Only for the alignment.
    void *align_ptr_;               ///< Only for the alignment.
    uint8_t bytes[TPP_UART_BYTES];  ///< The port's state.
} tpp_uart;

/**
 * Opens a UART by name and makes it raw 8N1 and non-blocking: a tty path on a computer
 * (termios), "uart<N>" of tpp_board_uarts on a board. The port owns what it opened. OK;
 * INVALID_ARGUMENT (NULL, a name that is none); IO (the system refused: tpp_uart_error
 * says why). On failure nothing stays open.
 * @param u the storage of the UART @param name the tty path or "uart<N>" @return
 * TPP_LINK_OK, or an error code as above
 */
int32_t tpp_uart_open(tpp_uart *u, const char *name);

/**
 * Uses a UART that the caller opened: a descriptor of a non-blocking tty on a computer,
 * an index of tpp_board_uarts on a board. Its modes are left as they are and
 * tpp_uart_close leaves it open. OK; INVALID_ARGUMENT (not a UART of this port, or not
 * non-blocking).
 * @param u the storage of the UART @param handle the descriptor or the board index
 * @return TPP_LINK_OK, or an error code as above
 */
int32_t tpp_uart_adopt(tpp_uart *u, int handle);

/**
 * Takes the bytes that are there now, at most cap, into buf; *len is how many (0:
 * nothing, also when the line has hung up). Never blocks. OK; INVALID_ARGUMENT (NULL, cap
 * 0); BAD_STATE (closed); IO (the line failed: tpp_uart_error).
 * @param u the UART @param buf receives the bytes @param cap the room at buf @param len
 * receives how many bytes came @return TPP_LINK_OK, or an error code as above
 */
int32_t tpp_uart_read(tpp_uart *u, uint8_t *buf, uint32_t cap, uint32_t *len);

/**
 * Gives the line as many of the len bytes as it takes now; *taken is how many (below len:
 * the line is full, offer the rest later). Never blocks. A line that has hung up takes
 * every byte and drops it. OK; INVALID_ARGUMENT (NULL); BAD_STATE (closed); IO (the line
 * failed: *taken is what went before).
 * @param u the UART @param data the bytes to send @param len how many there are
 * @param taken receives how many the line took @return TPP_LINK_OK, or an error code as
 * above
 */
int32_t tpp_uart_write(tpp_uart *u, const uint8_t *data, uint32_t len, uint32_t *taken);

/**
 * Sleeps until bytes may be readable, or until until_ms of tpp_os_now_ms() (UINT64_MAX:
 * for ever; a time already past: return at once). OK, also when it returns early (a
 * signal, a hang-up, an error to read); the caller reads and asks again. INVALID_ARGUMENT
 * (NULL); BAD_STATE (closed); IO (the wait failed).
 * @param u the UART @param until_ms the time of tpp_os_now_ms() to wait until @return
 * TPP_LINK_OK, or an error code as above
 */
int32_t tpp_uart_wait(tpp_uart *u, uint64_t until_ms);

/**
 * Gives the UART the application's signal (api.md section 7.2), for a port that has none
 * of its own (termios, an adopted UART of ESP-IDF): tpp_uart_wake wakes it and
 * tpp_uart_wait sleeps on it beside the line. NULL: none. Call it after open or adopt,
 * before the first wait, never while one runs; the signal is initialised by the task that
 * waits and outlives the UART. A port with a signal or a queue of its own (Pico, Zephyr,
 * the UART that ESP-IDF opened) keeps using it and ignores this.
 * @param u the UART @param wake the signal, or NULL for none
 */
void tpp_uart_set_wake(tpp_uart *u, tpp_os_signal *wake);

/**
 * Ends a tpp_uart_wait that sleeps, or the next one, from outside: any task and any
 * interrupt handler; never blocks, allocates nothing. The wait then returns OK, with or
 * without bytes. A wake that finds nobody waiting is kept, so the next wait returns at
 * once; two wakes before a wait end one wait. OK; UNSUPPORTED when the UART has no signal
 * or queue to wake (none given by tpp_uart_set_wake and none of the port's own);
 * INVALID_ARGUMENT (NULL); BAD_STATE (closed).
 * @param u the UART @return TPP_LINK_OK, or an error code as above
 */
int32_t tpp_uart_wake(tpp_uart *u);

/** Closes what tpp_uart_open opened (nothing of what tpp_uart_adopt was given); the UART
 * is then closed. Harmless on a NULL, a closed or a zeroed one, and twice. @param u the
 * UART */
void tpp_uart_close(tpp_uart *u);

/** The handle in use: the descriptor of a computer, the index of a board; -1 when closed.
 * @param u the UART @return the handle, or -1 */
int tpp_uart_handle(const tpp_uart *u);

/** The error number of the last IO result of this UART (errno on a computer); 0 when
 * there was none. Survives close. @param u the UART @return the error number, or 0 */
int tpp_uart_error(const tpp_uart *u);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_PLATFORMS_STACKS_UART_UART_H_ */
