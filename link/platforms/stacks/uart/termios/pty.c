// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/uart/termios/pty.c The pseudo-terminal of the termios
 * port: a master side that the port holds and a slave that a peer opens by its path; see
 * termios.h. @ingroup link_stacks */
/// Asks the C library for the interfaces of POSIX.1-2008.
#define _POSIX_C_SOURCE                                                              \
    200809L /* NOLINT(bugprone-reserved-identifier,cert-dcl37-c,cert-dcl51-cpp): the \
               name is that of POSIX */
/// Asks the C library for the X/Open interfaces of issue 7 (posix_openpt, grantpt,
/// unlockpt, ptsname).
#define _XOPEN_SOURCE                                                                    \
    700 /* NOLINT(bugprone-reserved-identifier,cert-dcl37-c,cert-dcl51-cpp): the name is \
           that of POSIX */
#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "link/platforms/stacks/uart/termios/state.h"

/** posix_openpt, asked again (at most eight times) while it fails with something that is
 * no errno: when processes allocate ptys at the same moment macOS refuses one of them
 * with a negative errno and accepts the very next try. A real refusal (EMFILE, ENOENT,
 * ...) has a positive errno and is final. @return the master descriptor, or -1 with errno
 * set */
static int open_ptmx(void) {
    int m = -1;
    for (int tries = 0; tries < 8; tries++) {
        errno = 0;
        m = posix_openpt(O_RDWR | O_NOCTTY);
        if (m >= 0 || errno > 0) {
            break;
        }
    }
    return m;
}

int32_t tpp_uart_termios_open_pty(tpp_uart *u, char *name, uint32_t name_cap) {
    if (u == NULL || name == NULL || name_cap == 0u) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    memset(u, 0, sizeof *u);
    tpp_termios_state *st = tpp_termios_of(u);
    st->fd = -1;
    st->slave_fd = -1;
    int m = open_ptmx();
    if (m < 0) {
        st->last_errno = errno;
        return TPP_LINK_E_IO;
    }
    const char *sname = NULL;
    int s = -1;
    if (grantpt(m) == 0 && unlockpt(m) == 0) {
        sname = ptsname(m);
    }
    if (sname != NULL && strlen(sname) < name_cap) {
        s = open(sname, O_RDWR | O_NOCTTY | O_NONBLOCK);
    }
    if (s < 0 || tpp_termios_prepare(s) != 0 || tpp_termios_prepare(m) != 0) {
        st->last_errno = errno;
        if (s >= 0) {
            close(s);
        }
        close(m);
        return sname != NULL && strlen(sname) >= name_cap ? TPP_LINK_E_BUFFER_TOO_SMALL
                                                          : TPP_LINK_E_IO;
    }
    memcpy(name, sname, strlen(sname) + 1u);
    st->open = 1;
    st->fd = m;
    st->slave_fd = s;
    st->owned = 1;
    return TPP_LINK_OK;
}
