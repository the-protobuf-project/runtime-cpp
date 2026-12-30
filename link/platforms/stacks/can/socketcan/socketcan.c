// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/platforms/stacks/can/socketcan/socketcan.c
 * The CAN port on Linux SocketCAN (a raw socket on an interface such as can0 or vcan0): tpp_can_* over socket(PF_CAN, SOCK_RAW, CAN_RAW).
 * NOT RUN: this file has never been compiled or run (the machine that wrote it is not Linux and has no linux/can.h; it was written from the documentation of SocketCAN).
 * See ../../../README.md. What it does and does not do: a frame the kernel accepts is reported SENT at once (the kernel queue does not say when it is on the bus); a loss
 * in the receive queue is not seen (SO_RXQ_OVFL is not read); bus-off recovery is the kernel's, so the interface must be set up with "ip link set can0 type can restart-ms 100"
 * and the port claims TPP_CAN_CAP_AUTO_RECOVER; FD frames when the socket takes CAN_RAW_FD_FRAMES (the interface needs "fd on"). The bit rate is set outside, with ip link.
 * @ingroup link_stacks */
#define _GNU_SOURCE
#include <errno.h>
#include <net/if.h>
#include <poll.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#include <linux/can.h>
#include <linux/can/error.h>
#include <linux/can/raw.h>

#include "link/platforms/stacks/can/can.h"
#include "tpp/link/codes.h"

/** The state of the port, kept in the bytes of tpp_can. */
typedef struct {
    int fd;            /**< the socket, -1 when closed */
    int owned;         /**< 1: tpp_can_close closes the socket */
    uint8_t state;     /**< the state of the controller as the error frames told */
    uint8_t fd_frames; /**< whether FD frames are on */
    uint8_t sent_owed; /**< a SENT event is owed to the application */
    uint32_t sent_tag; /**< its tag */
} port_t;

_Static_assert(sizeof(port_t) <= sizeof(tpp_can), "the state of the SocketCAN port must fit tpp_can");

/** The port's own state, in the bytes of the handle. @param c the port @return its state */
static port_t *of(tpp_can *c) {
    return (port_t *)(void *)c->bytes;
}

/** Sets the port up over socket fd: the error frames it reports, CAN FD frames, and whether it closes fd itself. @param c the port @param fd the socket
 * @param owned 1 when tpp_can_close closes fd */
static void set_up(tpp_can *c, int fd, int owned) {
    port_t *p = of(c);
    const can_err_mask_t errs = CAN_ERR_BUSOFF | CAN_ERR_CRTL | CAN_ERR_RESTARTED;
    const int on = 1;
    memset(c, 0, sizeof *c);
    p->fd = fd;
    p->owned = owned;
    p->state = TPP_CAN_ERROR_ACTIVE;
    p->fd_frames = setsockopt(fd, SOL_CAN_RAW, CAN_RAW_FD_FRAMES, &on, sizeof on) == 0;
    (void)setsockopt(fd, SOL_CAN_RAW, CAN_RAW_ERR_FILTER, &errs, sizeof errs);
}

int32_t tpp_can_open(tpp_can *c, const char *name) {
    struct ifreq ifr;
    struct sockaddr_can addr;
    int fd;
    if (c == NULL || name == NULL || strlen(name) >= IFNAMSIZ) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    fd = socket(PF_CAN, SOCK_RAW | SOCK_NONBLOCK | SOCK_CLOEXEC, CAN_RAW);
    if (fd < 0) {
        return TPP_LINK_E_IO;
    }
    memset(&ifr, 0, sizeof ifr);
    memcpy(ifr.ifr_name, name, strlen(name));
    memset(&addr, 0, sizeof addr);
    addr.can_family = AF_CAN;
    if (ioctl(fd, SIOCGIFINDEX, &ifr) != 0) {
        goto fail;
    }
    addr.can_ifindex = ifr.ifr_ifindex;
    if (bind(fd, (const struct sockaddr *)&addr, sizeof addr) != 0) {
        goto fail;
    }
    set_up(c, fd, 1);
    return TPP_LINK_OK;
fail:
    close(fd);
    return TPP_LINK_E_IO;
}

int32_t tpp_can_adopt(tpp_can *c, int handle) {
    if (c == NULL || handle < 0) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    set_up(c, handle, 0); /* the application made it a bound, non-blocking CAN_RAW socket */
    return TPP_LINK_OK;
}

int32_t tpp_can_filters(tpp_can *c, const tpp_can_filter *f, uint32_t n) {
    struct can_filter k[CAN_RAW_FILTER_MAX];
    if (n == 0u) {
        return TPP_LINK_OK;
    }
    if (n > CAN_RAW_FILTER_MAX) {
        return TPP_LINK_E_BUFFER_TOO_SMALL; /* the socket keeps its filters: the driver checks */
    }
    for (uint32_t i = 0; i < n; i++) {
        const int ext = (f[i].flags & TPP_CAN_F_EXT) != 0u;
        k[i].can_id = f[i].id | (ext ? CAN_EFF_FLAG : 0u);
        k[i].can_mask = f[i].mask | CAN_EFF_FLAG; /* the format is always compared */
    }
    return setsockopt(of(c)->fd, SOL_CAN_RAW, CAN_RAW_FILTER, k, n * sizeof k[0]) == 0 ? TPP_LINK_OK : TPP_LINK_E_IO;
}

int32_t tpp_can_write(tpp_can *c, const tpp_can_frame *f, uint32_t tag) {
    port_t *p = of(c);
    struct canfd_frame z;
    const int fd_frame = (f->flags & (TPP_CAN_F_FD | TPP_CAN_F_BRS)) != 0u;
    if (fd_frame && !p->fd_frames) {
        return TPP_LINK_E_UNSUPPORTED;
    }
    if (p->state == TPP_CAN_BUS_OFF) {
        return TPP_LINK_E_IO;
    }
    if (p->sent_owed) {
        return TPP_LINK_E_WOULD_BLOCK; /* one frame at a time: the SENT of the one before comes first */
    }
    memset(&z, 0, sizeof z);
    z.can_id = f->id | ((f->flags & TPP_CAN_F_EXT) != 0u ? CAN_EFF_FLAG : 0u);
    z.len = f->len;
    z.flags = (f->flags & TPP_CAN_F_BRS) != 0u ? CANFD_BRS : 0u;
    memcpy(z.data, f->data, f->len);
    const ssize_t n = write(p->fd, &z, fd_frame ? CANFD_MTU : CAN_MTU);
    if (n < 0) {
        return (errno == EAGAIN || errno == ENOBUFS) ? TPP_LINK_E_WOULD_BLOCK : TPP_LINK_E_IO;
    }
    p->sent_owed = 1;
    p->sent_tag = tag;
    return TPP_LINK_OK;
}

/** The state that one error frame tells, or 0 when it says nothing about the state. @param z the error frame @param old the state before (unused)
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
        if ((d & (CAN_ERR_CRTL_ACTIVE | CAN_ERR_CRTL_TX_WARNING | CAN_ERR_CRTL_RX_WARNING)) != 0u) {
            return TPP_CAN_ERROR_ACTIVE;
        }
    }
    (void)old;
    return 0;
}

int32_t tpp_can_next(tpp_can *c, tpp_can_event *ev) {
    port_t *p = of(c);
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
        ev->frame.id = z.can_id & ((z.can_id & CAN_EFF_FLAG) != 0u ? CAN_EFF_MASK : CAN_SFF_MASK);
        ev->frame.len = z.len;
        ev->frame.flags = (uint8_t)(((z.can_id & CAN_EFF_FLAG) != 0u ? TPP_CAN_F_EXT : 0u) | (n == (ssize_t)CANFD_MTU ? TPP_CAN_F_FD : 0u) |
                                    ((n == (ssize_t)CANFD_MTU && (z.flags & CANFD_BRS) != 0u) ? TPP_CAN_F_BRS : 0u));
        memcpy(ev->frame.data, z.data, z.len);
        return 1;
    }
}

int32_t tpp_can_abort(tpp_can *c) {
    (void)c;
    return 0; /* a frame the kernel took cannot be taken back: its SENT is reported at once */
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
    port_t *p = of(c);
    const uint64_t now = tpp_can_now_ms(c);
    struct pollfd pf = {.fd = p->fd, .events = POLLIN};
    if (p->sent_owed || until_ms <= now) {
        return TPP_LINK_OK;
    }
    (void)poll(&pf, 1, until_ms == UINT64_MAX ? -1 : (int)((until_ms - now) > 2000000000u ? 2000000000u : (until_ms - now)));
    return TPP_LINK_OK; /* early returns are allowed: a signal, an error */
}

uint32_t tpp_can_caps(const tpp_can *c) {
    return TPP_CAN_CAP_AUTO_RECOVER | (((const port_t *)(const void *)c->bytes)->fd_frames ? TPP_CAN_CAP_FD : 0u);
}

void tpp_can_close(tpp_can *c) {
    port_t *p = of(c);
    if (p->fd > 0 && p->owned) {
        close(p->fd);
    }
    memset(c, 0, sizeof *c);
}
