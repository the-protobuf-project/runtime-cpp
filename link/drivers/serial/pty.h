// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/serial/pty.h
 * A serial line over a UART, as a transport (api.md section 7). The line is a tpp_uart of
 * the UART port that the build names (stacks/uart/uart.h: termios on a computer, a vendor
 * HAL on a board); this driver uses nothing else of the system. On a computer one end of
 * a test line is the master side of a pseudo-terminal (tpp_host_pty_open_master, which
 * also gives the device path; defined by pty_master.c, only where the port is termios);
 * the other end opens that path (tpp_host_pty_open_device) and is any program that can
 * open a tty, a second Link included. Both are raw (8 bits, no echo, no translation) and
 * non-blocking. Facts stated: ORDERED only. It is a byte stream with arbitrary chunking
 * (no BOUNDARIES), and a serial line may lose or flip bytes (no INTEGRITY, no RELIABLE).
 * send is all or nothing: the unit is copied into the caller's tx buffer (WOULD_BLOCK
 * when it does not fit) and written as the line takes it; receive and flush keep writing.
 * The master keeps the slave open, so it never sees a hang-up before the peer attaches.
 * No allocation; caller memory only.
 * @ingroup link_serial */
#ifndef TPP_HOST_PTY_PTY_H_
#define TPP_HOST_PTY_PTY_H_

#include <stdint.h>

#include "link/platforms/stacks/uart/uart.h"
#include "tpp/link/transport.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The default unit size stated when the configuration gives 0. */
#define TPP_HOST_PTY_DEFAULT_MTU 128u

/** What the caller gives: the packet size stated and the memory for bytes accepted but
 * not yet written. */
typedef struct tpp_host_pty_config {
    uint32_t mtu; /**< 0 = TPP_HOST_PTY_DEFAULT_MTU, else at least 20 */
    /// holds accepted bytes; send takes at most tx_cap bytes at a time
    uint8_t *tx_buf;
    uint32_t tx_cap; /**< at least the largest framed unit (tpp_link_wire_unit_size) */
} tpp_host_pty_config;

/**
 * One end of the line: the UART, the tx buffer and the unit size. fd is the handle that
 * the port reports (tpp_uart_handle: the descriptor of a computer), -1 when closed, kept
 * here so that an end can be told open at a glance; last_errno is the error number of the
 * last real failure (tpp_uart_error). It fits the slot of a conn.
 */
typedef struct tpp_host_pty {
    tpp_uart uart; /**< the line */
    uint8_t *tx;   /**< the tx buffer: a unit and its framing */
    uint32_t mtu;  /**< the unit size stated to Link */
    /** @{ */ uint32_t tx_cap, tx_off, tx_len; /**< the size of the tx buffer, the bytes of it already written to the line, and the bytes in it */ /** @} */
    int fd; /**< the port's handle; -1 when closed */
    /// the error number of the last real failure (tpp_uart_error), 0 when none
    int last_errno;
} tpp_host_pty;

/** Reset p and take the configuration; the line is closed until a function below opens
 * it. INVALID_ARGUMENT for a NULL, a missing tx buffer or an mtu below 20. @param p the
 * pty @param cfg the configuration @return TPP_LINK_OK, or an error code as above */
int32_t tpp_host_pty_init(tpp_host_pty *p, const tpp_host_pty_config *cfg);

/** Use a line the caller opened (the handle that tpp_uart_adopt takes), which close
 * leaves open. INVALID_ARGUMENT for a bad configuration or a handle the port refuses.
 * @param p the pty @param cfg the configuration @param handle the handle of the open line
 * @return TPP_LINK_OK, or an error code as above */
int32_t tpp_host_pty_use(tpp_host_pty *p, const tpp_host_pty_config *cfg, int handle);

/** Sleep until bytes may be readable, or until_ms of tpp_os_now_ms() (UINT64_MAX: for
 * ever), or a wake (tpp_host_pty_wake): the wait of the UART. OK, also when early;
 * BAD_STATE when closed or the wait failed. @param p the pty @param until_ms the time to
 * wake at the latest, in ms of tpp_os_now_ms @return TPP_LINK_OK, or an error code as
 * above */
int32_t tpp_host_pty_wait(tpp_host_pty *p, uint64_t until_ms);

/** Gives the line the application's signal for a wake (tpp_uart_set_wake), or none: NULL.
 * After open or use, before the first wait. @param p the pty @param wake the
 * application's signal, or NULL */
void tpp_host_pty_set_wake(tpp_host_pty *p, tpp_os_signal *wake);

/** Ends a tpp_host_pty_wait that sleeps, or the next one (tpp_uart_wake): any task and
 * any interrupt handler. OK; UNSUPPORTED without a signal; INVALID_ARGUMENT (NULL);
 * BAD_STATE (closed). @param p the pty @return TPP_LINK_OK, or an error code as above */
int32_t tpp_host_pty_wake(tpp_host_pty *p);

/** Create a pty (the termios port only), make it raw, and copy the slave device path into
 * name (name_cap bytes, NUL included). @param p the pty @param cfg the configuration
 * @param name receives the path of the slave device @param name_cap its size, NUL
 * included @return TPP_LINK_OK, or an error code as above */
int32_t tpp_host_pty_open_master(tpp_host_pty *p, const tpp_host_pty_config *cfg,
                                 char *name, uint32_t name_cap);

/** Open a UART by name (the path of a master's slave or a real serial port on a computer)
 * raw and non-blocking; the line owns it. BAD_STATE when the port refuses (last_errno).
 * @param p the pty @param cfg the configuration @param path the path of the UART @return
 * TPP_LINK_OK, or an error code as above */
int32_t tpp_host_pty_open_device(tpp_host_pty *p, const tpp_host_pty_config *cfg,
                                 const char *path);

/** Write what the line takes of the accepted bytes. OK even when some remain (see
 * tpp_host_pty_pending). @param p the pty @return TPP_LINK_OK, or an error code as above
 */
int32_t tpp_host_pty_flush(tpp_host_pty *p);

/** Bytes accepted by send and not yet written to the line. @param p the pty @return bytes
 * accepted by send and not yet written to the line */
uint32_t tpp_host_pty_pending(const tpp_host_pty *p);

/** Close what the line opened (nothing of a line that use was given; safe to call twice).
 * Bytes still pending are lost. @param p the pty */
void tpp_host_pty_close(tpp_host_pty *p);

/** Fill out with send, receive and the facts (user = p). BAD_STATE when not open.
 * @param p the pty @param out receives the operations @return TPP_LINK_OK, or an error
 * code as above */
int32_t tpp_host_pty_ops(tpp_host_pty *p, tpp_link_transport_ops *out);

#ifdef __cplusplus
}
#endif

#endif /* TPP_HOST_PTY_PTY_H_ */
