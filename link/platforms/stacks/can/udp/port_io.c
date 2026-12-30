// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/can/udp/port_io.c
 * TEST ONLY: the functions of the CAN port (can.h) over two UDP sockets on 127.0.0.1
 * (udp.h) that send, receive and wait: a frame is "sent" when its datagram is written,
 * and its SENT event waits in the state (state.h) until tpp_can_next takes it. port.c
 * opens and closes the port.
 * @ingroup link_stacks */
#include TPP_SOCKETS_H

#include <limits.h>
#include <string.h>

#include "link/platforms/os/os.h"
#include "link/platforms/stacks/can/udp/state.h"
#include "link/platforms/stacks/can/udp/udp.h"
#include "tpp/link/codes.h"

/** Datagrams skipped (not frames) inside one call of tpp_can_next before it says "nothing
 * now". */
#define SKIP_LIMIT 64u

int32_t tpp_can_write(tpp_can *c, const tpp_can_frame *f, uint32_t tag) {
    uint8_t d[TPP_CAN_UDP_MAX];
    tpp_can_udp_state *s = tpp_can_udp_state_of(c);
    uint32_t n;
    if (s == NULL) {
        return TPP_LINK_E_IO;
    }
    n = tpp_can_udp_encode(f, d);
    if (n == 0u) {
        return TPP_LINK_E_UNSUPPORTED;
    }
    if (s->count >= TPP_CAN_UDP_TAGS) {
        return TPP_LINK_E_WOULD_BLOCK;
    }
    if (tpp_sock_send(s->fd, d, n, 0) < 0) {
        const int e = tpp_sock_errno();
        if (e == TPP_SOCK_EAGAIN || e == TPP_SOCK_ENOBUFS) {
            return TPP_LINK_E_WOULD_BLOCK;
        }
        if (e != TPP_SOCK_ECONNREFUSED) {
            return TPP_LINK_E_IO; /* a refusal by a peer that does not listen is no
                                     failure here: the datagram is lost, as on a bus with
                                     no one to ACK */
        }
    }
    s->tag[(s->head + s->count++) % TPP_CAN_UDP_TAGS] = tag;
    return TPP_LINK_OK;
}

int32_t tpp_can_next(tpp_can *c, tpp_can_event *ev) {
    uint8_t d[TPP_CAN_UDP_MAX + 1u];
    tpp_can_udp_state *s = tpp_can_udp_state_of(c);
    uint32_t i;
    if (s == NULL || ev == NULL) {
        return 0;
    }
    memset(ev, 0, sizeof *ev);
    if (s->count != 0u) {
        ev->kind = TPP_CAN_EV_SENT;
        ev->tag = s->tag[s->head];
        ev->ok = 1u;
        s->head = (uint8_t)((s->head + 1u) % TPP_CAN_UDP_TAGS);
        s->count--;
        return 1;
    }
    for (i = 0; i < SKIP_LIMIT; i++) {
        const long n = (long)tpp_sock_recv(s->fd, d, sizeof d, 0);
        if (n < 0 && tpp_sock_errno() == TPP_SOCK_ECONNREFUSED) {
            continue; /* an earlier datagram found nobody: not ours to report */
        }
        if (n < 0) {
            return 0;
        }
        if (tpp_can_udp_decode(d, (uint32_t)n, &ev->frame)) {
            ev->kind = TPP_CAN_EV_FRAME;
            return 1;
        }
    }
    return 0;
}

int32_t tpp_can_abort(tpp_can *c) {
    (void)c;
    return 0; /* a frame is on its way when write returns: nothing to drop */
}

int32_t tpp_can_recover(tpp_can *c) {
    (void)c;
    return TPP_LINK_E_BAD_STATE; /* the port has no bus-off */
}

int32_t tpp_can_wait(tpp_can *c, uint64_t until_ms) {
    const tpp_can_udp_state *s = tpp_can_udp_state_of(c);
    uint64_t now;
    int ms;
    if (s == NULL) {
        return TPP_LINK_E_BAD_STATE;
    }
    if (s->count != 0u) {
        return TPP_LINK_OK;
    }
    now = tpp_os_now_ms();
    ms = until_ms == UINT64_MAX               ? -1
         : until_ms <= now                    ? 0
         : until_ms - now > (uint64_t)INT_MAX ? INT_MAX
                                              : (int)(until_ms - now);
    (void)tpp_sock_poll(
        s->fd, ms); /* a datagram or the time ends it; an early return is allowed */
    return TPP_LINK_OK;
}

uint32_t tpp_can_caps(const tpp_can *c) {
    return tpp_can_udp_state_of(c) == NULL ? 0u : (TPP_CAN_CAP_FD | TPP_CAN_CAP_FIFO);
}

uint64_t tpp_can_now_ms(const tpp_can *c) {
    (void)c;
    return tpp_os_now_ms();
}
