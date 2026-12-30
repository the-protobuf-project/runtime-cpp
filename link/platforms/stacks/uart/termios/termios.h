// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/uart/termios/termios.h
 * What the termios port of the UART port (stacks/uart/uart.h) offers beyond it, for a
 * computer: a pseudo-terminal whose master side the port holds, so that a program, a test
 * or a second Link can open the slave device by its path as a serial line. The serial
 * driver never includes this header.
 * @ingroup link_stacks */
#ifndef TPP_LINK_PLATFORMS_STACKS_UART_TERMIOS_TERMIOS_H_
#define TPP_LINK_PLATFORMS_STACKS_UART_TERMIOS_TERMIOS_H_

#include <stdint.h>

#include "link/platforms/stacks/uart/uart.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Creates a pseudo-terminal, makes both ends raw and non-blocking, keeps the slave open
 * (the master then never sees a hang-up before a peer attaches), and uses the master as
 * u, which owns both ends: tpp_uart_close closes them. The path of the slave device is
 * copied into name (name_cap bytes, NUL included). OK; INVALID_ARGUMENT (NULL, name_cap
 * 0); BUFFER_TOO_SMALL (the path does not fit); IO (the system refused: tpp_uart_error
 * says why). On failure nothing stays open.
 * @param u the storage of the UART @param name receives the path of the slave device
 * @param name_cap the bytes at name @return TPP_LINK_OK, or an error code as above
 */
int32_t tpp_uart_termios_open_pty(tpp_uart *u, char *name, uint32_t name_cap);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_PLATFORMS_STACKS_UART_TERMIOS_TERMIOS_H_ */
