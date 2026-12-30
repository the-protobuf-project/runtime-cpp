// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/can/socketcan/socketcan_io.c
 * NOT RUN: the CAN port on Linux SocketCAN, its sending, its events and its wait: a frame
 * the kernel accepts is reported SENT at once, the error frames are turned into STATE
 * events, and the wait is a poll on the socket. Never compiled, as socketcan.c, which
 * opens the socket.
 * @ingroup link_stacks */
#define _GNU_SOURCE
#include <errno.h>
#include <poll.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <linux/can.h>
#include <linux/can/error.h>

#include "link/platforms/stacks/can/can.h"
#include "link/platforms/stacks/can/socketcan/port.h"
#include "tpp/link/codes.h"

int32_t tpp_can_write(tpp_can *c, const tpp_can_frame *f, uint32_t tag) {
    tpp_socketcan_port *p = tpp_socketcan_of(c);
    struct canfd_frame z;
    const int fd_frame = (f->flags & (TPP_CAN_F_FD | TPP_CAN_F_BRS)) != 0u;
    if (fd_frame && !p->fd_frames) {
        return TPP_LINK_E_UNSUPPORTED;
    }
    if (p->state == TPP_CAN_BUS_OFF) {
        return TPP_LINK_E_IO;
    }
    if (p->sent_owed) {
        return TPP_LINK_E_WOULD_BLOCK; /* one frame at a time: the SENT of the one before
                                          comes first */
    }
    memset(&z, 0, sizeof z);
    z.can_id = f->id | ((f->flags & TPP_CAN_F_EXT) != 0u ? CAN_EFF_FLAG : 0u);
    z.len = f->len;
    z.flags = (f->flags & TPP_CAN_F_BRS) != 0u ? CANFD_BRS : 0u;
    memcpy(z.data, f->data, f->len);
    const ssize_t n = write(p->fd, &z, fd_frame ? CANFD_MTU : CAN_MTU);
    if (n < 0) {
        return (errno == EAGAIN || errno == ENOBUFS) ? TPP_LINK_E_WOULD_BLOCK
                                                     : TPP_LINK_E_IO;
    }
    p->sent_owed = 1;
    p->sent_tag = tag;
    return TPP_LINK_OK;
}

/** The state that one error frame tells, or 0 when it says nothing about the state.
 * @param z the error frame @param old the state before (unused)
 * @return the new TPP_CAN_* state, or 0 */
static int state_of(const struct canfd_frame *z, uint8_t old) {
    if ((z->can_id & CAN_ERR_BUSOFF) != 0u) {
        return TPP_CAN_BUS_OFF;
    }
    if ((z->can_id & CAN_ERR_RESTARTED) != 0u) {
        return TPP_CAN_ERROR_ACTIVE;
    }
    if ((z->can_id & CAN_ERR_CRTL) != 0u) {
        const uint8_t d = z->data[1];
        if ((d & (CAN_ERR_CRTL_TX_PASSIVE | CAN_ERR_CRTL_RX_PASSIVE)) != 0u) {
            return TPP_CAN_ERROR_PASSIVE;
        }
        if ((d & (CAN_ERR_CRTL_ACTIVE | CAN_ERR_CRTL_TX_WARNING |
                  CAN_ERR_CRTL_RX_WARNING)) != 0u) {
            return TPP_CAN_ERROR_ACTIVE;
        }
    }
    (void)old;
    return 0;
}

int32_t tpp_can_next(tpp_can *c, tpp_can_event *ev) {
    tpp_socketcan_port *p = tpp_socketcan_of(c);
    struct canfd_frame z;
    memset(ev, 0, sizeof *ev);
    if (p->sent_owed) {
        p->sent_owed = 0;
        ev->kind = TPP_CAN_EV_SENT;
        ev->tag = p->sent_tag;
        ev->ok = 1;
        return 1;
    }
    for (;;) {
        const ssize_t n = read(p->fd, &z, sizeof z);
        if (n != (ssize_t)CAN_MTU && n != (ssize_t)CANFD_MTU) {
            return 0; /* nothing now (EAGAIN) or an error that the next wait shows */
        }
        if ((z.can_id & CAN_ERR_FLAG) != 0u) {
            const int s = state_of(&z, p->state);
            if (s == 0 || s == p->state) {
                continue;
            }
            p->state = (uint8_t)s;
            ev->kind = TPP_CAN_EV_STATE;
            ev->state = (uint8_t)s;
            return 1;
        }
        if ((z.can_id & CAN_RTR_FLAG) != 0u) {
            continue;
        }
        ev->kind = TPP_CAN_EV_FRAME;
        ev->frame.id =
            z.can_id & ((z.can_id & CAN_EFF_FLAG) != 0u ? CAN_EFF_MASK : CAN_SFF_MASK);
        ev->frame.len = z.len;
        ev->frame.flags =
            (uint8_t)(((z.can_id & CAN_EFF_FLAG) != 0u ? TPP_CAN_F_EXT : 0u) |
                      (n == (ssize_t)CANFD_MTU ? TPP_CAN_F_FD : 0u) |
                      ((n == (ssize_t)CANFD_MTU && (z.flags & CANFD_BRS) != 0u)
                           ? TPP_CAN_F_BRS
                           : 0u));
        memcpy(ev->frame.data, z.data, z.len);
        return 1;
    }
}

int32_t tpp_can_abort(tpp_can *c) {
    (void)c;
    return 0; /* a frame the kernel took cannot be taken back: its SENT is reported at
                 once */
}

int32_t tpp_can_recover(tpp_can *c) {
    (void)c;
    return TPP_LINK_OK; /* the kernel restarts the interface (restart-ms) */
}

uint64_t tpp_can_now_ms(const tpp_can *c) {
    struct timespec t;
    (void)c;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000u + (uint64_t)t.tv_nsec / 1000000u;
}

int32_t tpp_can_wait(tpp_can *c, uint64_t until_ms) {
    tpp_socketcan_port *p = tpp_socketcan_of(c);
    const uint64_t now = tpp_can_now_ms(c);
    struct pollfd pf = {.fd = p->fd, .events = POLLIN};
    if (p->sent_owed || until_ms <= now) {
        return TPP_LINK_OK;
    }
    (void)poll(
        &pf, 1,
        until_ms == UINT64_MAX
            ? -1
            : (int)((until_ms - now) > 2000000000u ? 2000000000u : (until_ms - now)));
    return TPP_LINK_OK; /* early returns are allowed: a signal, an error */
}
