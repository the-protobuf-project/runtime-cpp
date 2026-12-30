// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/udp/wait.c The wait of the UDP transport and the wake from outside
 * (api.md sections 7.1 and 7.2); see udp.h. The calls to the system are those of the
 * sockets port. @ingroup link_udp */
#include TPP_SOCKETS_H

#include <limits.h>

#include "link/drivers/udp/udp.h"
#include "link/platforms/os/os.h"

/** Milliseconds from now to until_ms, for a poll: 0 when it has come, -1 for ever
 * (UINT64_MAX), at most INT_MAX (a wait may return early). @param until_ms the time to
 * wait for, in ms @return the timeout of the poll */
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

int32_t tpp_host_udp_wait(tpp_host_udp *u, uint64_t until_ms) {
    if (u == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (u->fd < 0) {
        return TPP_LINK_E_BAD_STATE;
    }
    if (tpp_sock_poll_wake(u->fd, u->wake, timeout_of(until_ms)) <
        0) { /* a wake, bytes or the time end it; with no signal this is a plain poll */
        const int e = tpp_sock_errno();
        if (e != TPP_SOCK_EINTR) { /* a signal ends a wait early, which is allowed */
            u->last_errno = e;
            return TPP_LINK_E_BAD_STATE;
        }
    }
    return TPP_LINK_OK;
}

void tpp_host_udp_set_wake(tpp_host_udp *u, tpp_os_signal *wake) {
    if (u != NULL) {
        u->wake = wake;
    }
}

int32_t tpp_host_udp_wake(tpp_host_udp *u) {
    if (u == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (u->wake == NULL) {
        return TPP_LINK_E_UNSUPPORTED;
    }
    tpp_os_signal_wake(u->wake);
    return TPP_LINK_OK;
}
