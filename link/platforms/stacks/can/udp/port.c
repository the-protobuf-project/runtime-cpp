// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/can/udp/port.c
 * TEST ONLY: the functions of the CAN port (can.h) over two UDP sockets on 127.0.0.1
 * (udp.h) that open and close it and tell what it is; the sending and the receiving are
 * in port_io.c. The state of a tpp_can is the descriptor and the tags of frames written
 * whose SENT event has not been taken (state.h): a frame is "sent" when its datagram is
 * written.
 * @ingroup link_stacks */
#include TPP_SOCKETS_H

#include <string.h>

#include "link/platforms/stacks/can/udp/state.h"
#include "link/platforms/stacks/can/udp/udp.h"
#include "tpp/link/codes.h"

/** The socket buffers: a burst of the frames of one unit goes out with no pacing, and the
 * system default can overflow. */
#define SOCKET_BUFFER (1 << 20)

TPP_LINK_STATIC_ASSERT(sizeof(tpp_can_udp_state) <= TPP_CAN_BYTES,
                       "the state of the UDP CAN port fits a tpp_can");

/** Parses "127.0.0.1:PORT" up to the end or a comma into port; the end of the text read,
 * or NULL. @param t the text @param port where the port goes @return the end of the text
 * read, or NULL */
static const char *parse_addr(const char *t, uint16_t *port) {
    static const char kHost[] = "127.0.0.1:";
    unsigned long v = 0;
    uint32_t n = 0;
    if (strncmp(t, kHost, sizeof kHost - 1u) != 0) {
        return NULL;
    }
    for (t += sizeof kHost - 1u; *t >= '0' && *t <= '9' && n < 6u; t++, n++) {
        v = v * 10u + (unsigned long)(*t - '0');
    }
    if (n == 0u || v > 65535u) {
        return NULL;
    }
    *port = (uint16_t)v;
    return t;
}

/** Makes an address of 127.0.0.1 and a port. @param a where the address goes @param port
 * the port */
static void make_addr(struct sockaddr_in *a, uint16_t port) {
    memset(a, 0, sizeof *a);
    a->sin_family = AF_INET;
    a->sin_port = tpp_sock_htons(port);
    (void)tpp_sock_inet_pton(AF_INET, "127.0.0.1", &a->sin_addr);
}

int32_t tpp_can_open(tpp_can *c, const char *name) {
    uint16_t lp, pp;
    const char *t;
    struct sockaddr_in a;
    int fd, flags, big = SOCKET_BUFFER;
    tpp_can_udp_state *s;
    if (c == NULL || name == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (strncmp(name, "udp:", 4) == 0) {
        name += 4;
    }
    t = parse_addr(name, &lp);
    if (t == NULL || *t != ',') {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    t = parse_addr(t + 1, &pp);
    if (t == NULL || *t != '\0' || pp == 0u) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    fd = tpp_sock_socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) {
        return TPP_LINK_E_IO;
    }
    make_addr(&a, lp);
    flags = tpp_sock_fcntl(fd, TPP_SOCK_F_GETFL, 0);
    (void)tpp_sock_setsockopt(fd, SOL_SOCKET, SO_RCVBUF, &big, sizeof big);
    (void)tpp_sock_setsockopt(fd, SOL_SOCKET, SO_SNDBUF, &big, sizeof big);
    if (flags < 0 ||
        tpp_sock_fcntl(fd, TPP_SOCK_F_SETFL, flags | TPP_SOCK_O_NONBLOCK) != 0 ||
        tpp_sock_bind(fd, (struct sockaddr *)&a, sizeof a) != 0) {
        tpp_sock_close(fd);
        return TPP_LINK_E_IO;
    }
    make_addr(&a, pp);
    if (tpp_sock_connect(fd, (struct sockaddr *)&a, sizeof a) !=
        0) { /* a datagram socket: only fixes the peer; nobody has to listen there */
        tpp_sock_close(fd);
        return TPP_LINK_E_IO;
    }
    memset(c, 0, sizeof *c);
    s = (tpp_can_udp_state *)(void *)c->bytes;
    s->fd = fd;
    s->open = 1u;
    return TPP_LINK_OK;
}

int32_t tpp_can_adopt(tpp_can *c, int handle) {
    (void)c;
    (void)handle;
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_can_filters(tpp_can *c, const tpp_can_filter *f, uint32_t n) {
    (void)c;
    (void)f;
    (void)n;
    return TPP_LINK_OK; /* every frame passes: the driver checks the identifier itself */
}

void tpp_can_close(tpp_can *c) {
    tpp_can_udp_state *s = c == NULL ? NULL : tpp_can_udp_state_of(c);
    if (s != NULL) {
        tpp_sock_close(s->fd);
    }
    if (c != NULL) {
        memset(c, 0, sizeof *c);
    }
}

int tpp_can_udp_fd(const tpp_can *c) {
    const tpp_can_udp_state *s = c == NULL ? NULL : tpp_can_udp_state_of(c);
    return s == NULL ? -1 : s->fd;
}

uint32_t tpp_can_udp_pending(const tpp_can *c) {
    const tpp_can_udp_state *s = c == NULL ? NULL : tpp_can_udp_state_of(c);
    return s == NULL ? 0u : s->count;
}

uint16_t tpp_can_udp_port(const tpp_can *c) {
    struct sockaddr_in a;
    socklen_t n = (socklen_t)sizeof a;
    const tpp_can_udp_state *s = c == NULL ? NULL : tpp_can_udp_state_of(c);
    if (s == NULL || tpp_sock_getsockname(s->fd, (struct sockaddr *)&a, &n) != 0 ||
        a.sin_family != AF_INET) {
        return 0u;
    }
    return tpp_sock_ntohs(a.sin_port);
}
