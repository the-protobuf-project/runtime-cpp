// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/platforms/stacks/uart/termios/state.h
 * The state of the termios port, shared by termios.c and pty.c (not for the driver).
 * @ingroup link_stacks */
#ifndef TPP_LINK_PLATFORMS_STACKS_UART_TERMIOS_STATE_H_
#define TPP_LINK_PLATFORMS_STACKS_UART_TERMIOS_STATE_H_

#include "link/platforms/stacks/uart/termios/termios.h"
#include "tpp/link/codes.h"

/** What a tpp_uart holds on a computer. A zeroed one is closed (open is 0), whatever fd says. */
typedef struct tpp_termios_state {
    int open;             ///< non-zero while a descriptor is in use
    int fd;               ///< the line: a tty, or the master side of a pty
    int slave_fd;         ///< the other end that a master keeps open, else -1
    int owned;            ///< non-zero when the port opened the descriptor, so that close ends it
    int last_errno;       ///< the errno of the last IO result
    tpp_os_signal *wake;  ///< the application's signal (tpp_uart_set_wake), or NULL
} tpp_termios_state;

/** The state of u. @param u the UART @return its state */
static inline tpp_termios_state *tpp_termios_of(tpp_uart *u) {
    return (tpp_termios_state *)(void *)u->bytes;
}

/** Sets O_NONBLOCK and raw 8N1 on fd (no echo, signals or translation; reads return at once); 0 on success, -1 with errno set. @param fd the descriptor @return 0 on success, -1 with errno set */
int tpp_termios_prepare(int fd);

#endif /* TPP_LINK_PLATFORMS_STACKS_UART_TERMIOS_STATE_H_ */
