// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/platforms/stacks/can/udp/port.c
 * TEST ONLY: the functions of the CAN port (can.h) over two UDP sockets on 127.0.0.1 (udp.h). The state of a tpp_can is the descriptor and the tags of frames written whose SENT
 * event has not been taken: a frame is "sent" when its datagram is written.
 * @ingroup link_stacks */
#include TPP_SOCKETS_H

#include <limits.h>
#include <string.h>

#include "link/platforms/os/os.h"
#include "link/platforms/stacks/can/udp/udp.h"
#include "tpp/link/codes.h"

/** SENT events that wait for tpp_can_next; the driver writes one frame at a time, so a few are enough. */
#define TAGS 4u
/** Datagrams skipped (not frames) inside one call of tpp_can_next before it says "nothing now". */
#define SKIP_LIMIT 64u
/** The socket buffers: a burst of the frames of one unit goes out with no pacing, and the system default can overflow. */
#define SOCKET_BUFFER (1 << 20)

/** What the 64 bytes of a port hold. */
typedef struct state {
    int32_t fd;                      /**< the socket; -1 closed */
    uint8_t head, count, open, pad_; /**< the oldest waiting tag, how many wait, the port is open, padding */
    uint32_t tag[TAGS];              /**< the tags of the frames written, oldest first from head */
} state;

TPP_LINK_STATIC_ASSERT(sizeof(state) <= TPP_CAN_BYTES, "the state of the UDP CAN port fits a tpp_can");

/** The state of an open port, or NULL. @param c the port @return its state, or NULL when it is closed */
static state *st_of(const tpp_can *c) {
    state *s = (state *)(void *)((tpp_can *)c)->bytes;
    return s->open != 0u ? s : NULL;
}

/** Parses "127.0.0.1:PORT" up to the end or a comma into port; the end of the text read, or NULL. @param t the text @param port where the port goes @return the end of the text read, or NULL */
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

/** Makes an address of 127.0.0.1 and a port. @param a where the address goes @param port the port */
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
    state *s;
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
    if (flags < 0 || tpp_sock_fcntl(fd, TPP_SOCK_F_SETFL, flags | TPP_SOCK_O_NONBLOCK) != 0 || tpp_sock_bind(fd, (struct sockaddr *)&a, sizeof a) != 0) {
        tpp_sock_close(fd);
        return TPP_LINK_E_IO;
    }
    make_addr(&a, pp);
    if (tpp_sock_connect(fd, (struct sockaddr *)&a, sizeof a) != 0) { /* a datagram socket: only fixes the peer; nobody has to listen there */
        tpp_sock_close(fd);
        return TPP_LINK_E_IO;
    }
    memset(c, 0, sizeof *c);
    s = (state *)(void *)c->bytes;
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

int32_t tpp_can_write(tpp_can *c, const tpp_can_frame *f, uint32_t tag) {
    uint8_t d[TPP_CAN_UDP_MAX];
    state *s = st_of(c);
    uint32_t n;
    if (s == NULL) {
        return TPP_LINK_E_IO;
    }
    n = tpp_can_udp_encode(f, d);
    if (n == 0u) {
        return TPP_LINK_E_UNSUPPORTED;
    }
    if (s->count >= TAGS) {
        return TPP_LINK_E_WOULD_BLOCK;
    }
    if (tpp_sock_send(s->fd, d, n, 0) < 0) {
        const int e = tpp_sock_errno();
        if (e == TPP_SOCK_EAGAIN || e == TPP_SOCK_ENOBUFS) {
            return TPP_LINK_E_WOULD_BLOCK;
        }
        if (e != TPP_SOCK_ECONNREFUSED) {
            return TPP_LINK_E_IO; /* a refusal by a peer that does not listen is no failure here: the datagram is lost, as on a bus with no one to ACK */
        }
    }
    s->tag[(s->head + s->count++) % TAGS] = tag;
    return TPP_LINK_OK;
}

int32_t tpp_can_next(tpp_can *c, tpp_can_event *ev) {
    uint8_t d[TPP_CAN_UDP_MAX + 1u];
    state *s = st_of(c);
    uint32_t i;
    if (s == NULL || ev == NULL) {
        return 0;
    }
    memset(ev, 0, sizeof *ev);
    if (s->count != 0u) {
        ev->kind = TPP_CAN_EV_SENT;
        ev->tag = s->tag[s->head];
        ev->ok = 1u;
        s->head = (uint8_t)((s->head + 1u) % TAGS);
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
    const state *s = st_of(c);
    uint64_t now;
    int ms;
    if (s == NULL) {
        return TPP_LINK_E_BAD_STATE;
    }
    if (s->count != 0u) {
        return TPP_LINK_OK;
    }
    now = tpp_os_now_ms();
    ms = until_ms == UINT64_MAX ? -1 : until_ms <= now ? 0 : until_ms - now > (uint64_t)INT_MAX ? INT_MAX : (int)(until_ms - now);
    (void)tpp_sock_poll(s->fd, ms); /* a datagram or the time ends it; an early return is allowed */
    return TPP_LINK_OK;
}

uint32_t tpp_can_caps(const tpp_can *c) {
    return st_of(c) == NULL ? 0u : (TPP_CAN_CAP_FD | TPP_CAN_CAP_FIFO);
}

uint64_t tpp_can_now_ms(const tpp_can *c) {
    (void)c;
    return tpp_os_now_ms();
}

void tpp_can_close(tpp_can *c) {
    state *s = c == NULL ? NULL : st_of(c);
    if (s != NULL) {
        tpp_sock_close(s->fd);
    }
    if (c != NULL) {
        memset(c, 0, sizeof *c);
    }
}

int tpp_can_udp_fd(const tpp_can *c) {
    const state *s = c == NULL ? NULL : st_of(c);
    return s == NULL ? -1 : s->fd;
}

uint32_t tpp_can_udp_pending(const tpp_can *c) {
    const state *s = c == NULL ? NULL : st_of(c);
    return s == NULL ? 0u : s->count;
}

uint16_t tpp_can_udp_port(const tpp_can *c) {
    struct sockaddr_in a;
    socklen_t n = (socklen_t)sizeof a;
    const state *s = c == NULL ? NULL : st_of(c);
    if (s == NULL || tpp_sock_getsockname(s->fd, (struct sockaddr *)&a, &n) != 0 || a.sin_family != AF_INET) {
        return 0u;
    }
    return tpp_sock_ntohs(a.sin_port);
}
