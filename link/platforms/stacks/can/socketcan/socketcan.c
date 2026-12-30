// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/can/socketcan/socketcan.c
 * The CAN port on Linux SocketCAN (a raw socket on an interface such as can0 or vcan0):
 * tpp_can_* over socket(PF_CAN, SOCK_RAW, CAN_RAW). NOT RUN: this file has never been
 * compiled or run (the machine that wrote it is not Linux and has no linux/can.h; it was
 * written from the documentation of SocketCAN). See ../../../README.md. What it does and
 * does not do: a frame the kernel accepts is reported SENT at once (the kernel queue does
 * not say when it is on the bus); a loss in the receive queue is not seen (SO_RXQ_OVFL is
 * not read); bus-off recovery is the kernel's, so the interface must be set up with "ip
 * link set can0 type can restart-ms 100" and the port claims TPP_CAN_CAP_AUTO_RECOVER; FD
 * frames when the socket takes CAN_RAW_FD_FRAMES (the interface needs "fd on"). The bit
 * rate is set outside, with ip link. This file opens, sets up and closes the socket;
 * socketcan_io.c sends, reads and waits (port.h is what they share).
 * @ingroup link_stacks */
#define _GNU_SOURCE
#include <net/if.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>

#include <linux/can.h>
#include <linux/can/error.h>
#include <linux/can/raw.h>

#include "link/platforms/stacks/can/can.h"
#include "link/platforms/stacks/can/socketcan/port.h"
#include "tpp/link/codes.h"

_Static_assert(sizeof(tpp_socketcan_port) <= sizeof(tpp_can),
               "the state of the SocketCAN port must fit tpp_can");

/** Sets the port up over socket fd: the error frames it reports, CAN FD frames, and
 * whether it closes fd itself. @param c the port @param fd the socket
 * @param owned 1 when tpp_can_close closes fd */
static void set_up(tpp_can *c, int fd, int owned) {
    tpp_socketcan_port *p = tpp_socketcan_of(c);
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
    set_up(c, handle,
           0); /* the application made it a bound, non-blocking CAN_RAW socket */
    return TPP_LINK_OK;
}

int32_t tpp_can_filters(tpp_can *c, const tpp_can_filter *f, uint32_t n) {
    struct can_filter k[CAN_RAW_FILTER_MAX];
    if (n == 0u) {
        return TPP_LINK_OK;
    }
    if (n > CAN_RAW_FILTER_MAX) {
        return TPP_LINK_E_BUFFER_TOO_SMALL; /* the socket keeps its filters: the driver
                                               checks */
    }
    for (uint32_t i = 0; i < n; i++) {
        const int ext = (f[i].flags & TPP_CAN_F_EXT) != 0u;
        k[i].can_id = f[i].id | (ext ? CAN_EFF_FLAG : 0u);
        k[i].can_mask = f[i].mask | CAN_EFF_FLAG; /* the format is always compared */
    }
    return setsockopt(tpp_socketcan_of(c)->fd, SOL_CAN_RAW, CAN_RAW_FILTER, k,
                      n * sizeof k[0]) == 0
               ? TPP_LINK_OK
               : TPP_LINK_E_IO;
}

uint32_t tpp_can_caps(const tpp_can *c) {
    return TPP_CAN_CAP_AUTO_RECOVER |
           (((const tpp_socketcan_port *)(const void *)c->bytes)->fd_frames
                ? TPP_CAN_CAP_FD
                : 0u);
}

void tpp_can_close(tpp_can *c) {
    tpp_socketcan_port *p = tpp_socketcan_of(c);
    if (p->fd > 0 && p->owned) {
        close(p->fd);
    }
    memset(c, 0, sizeof *c);
}
