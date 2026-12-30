// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/uart/termios/wait.c The wait of the UART port for a
 * computer and the wake from outside (api.md sections 7.1 and 7.2); see
 * stacks/uart/uart.h. @ingroup link_stacks */
/// Asks the C library for the interfaces of POSIX.1-2008.
/* The name is that of POSIX. */
/* NOLINTBEGIN(bugprone-reserved-identifier,cert-dcl37-c,cert-dcl51-cpp) */
#define _POSIX_C_SOURCE 200809L
/* NOLINTEND(bugprone-reserved-identifier,cert-dcl37-c,cert-dcl51-cpp) */
#include <errno.h>
#include <limits.h>
#include <stddef.h>

#include "link/platforms/os/os.h"
#include "link/platforms/os/posix/posix.h"
#include "link/platforms/stacks/uart/termios/state.h"

/** Milliseconds from now to until_ms, for a poll: 0 when it has come, -1 for ever
 * (UINT64_MAX), at most INT_MAX (a wait may return early). @param until_ms the time of
 * tpp_os_now_ms() to wait until @return the timeout of poll */
static int timeout_of(uint64_t until_ms) {
    if (until_ms == UINT64_MAX) {
        return -1;
    }
    const uint64_t now = tpp_os_now_ms();
    if (until_ms <= now) {
        return 0;
    }
    return until_ms - now > (uint64_t)INT_MAX ? INT_MAX : (int)(until_ms - now);
}

int32_t tpp_uart_wait(tpp_uart *u, uint64_t until_ms) {
    if (u == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    tpp_termios_state *s = tpp_termios_of(u);
    if (!s->open) {
        return TPP_LINK_E_BAD_STATE;
    }
    if (tpp_os_posix_poll(s->fd, s->wake, timeout_of(until_ms)) < 0 &&
        errno != EINTR) { /* a signal ends a wait early, which is allowed */
        s->last_errno = errno;
        return TPP_LINK_E_IO;
    }
    return TPP_LINK_OK;
}

void tpp_uart_set_wake(tpp_uart *u, tpp_os_signal *wake) {
    if (u != NULL) {
        tpp_termios_of(u)->wake = wake;
    }
}

int32_t tpp_uart_wake(tpp_uart *u) {
    if (u == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    const tpp_termios_state *s = tpp_termios_of(u);
    if (!s->open) {
        return TPP_LINK_E_BAD_STATE;
    }
    if (s->wake == NULL) {
        return TPP_LINK_E_UNSUPPORTED;
    }
    tpp_os_signal_wake(s->wake);
    return TPP_LINK_OK;
}
