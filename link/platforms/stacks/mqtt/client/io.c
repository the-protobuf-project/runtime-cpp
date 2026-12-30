// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/mqtt/client/io.c The calls of the minimal MQTT client to
 * the sockets port; see io.h. The build names the port by defining TPP_SOCKETS_H.
 * @ingroup link_stacks */
#include TPP_SOCKETS_H

#include <netinet/tcp.h>
#include <string.h>

#include "link/platforms/stacks/mqtt/client/io.h"
#include "tpp/link/codes.h"

/// Reads "a.b.c.d:port" into an address. @param s the text, or NULL @param a receives the
/// IPv4 address and the port @return 0 on success, -1 for text that is no such address
/// (or port 0)
static int split(const char *s, struct sockaddr_in *a) {
    char ip[16];
    const char *colon = s == NULL ? NULL : strrchr(s, ':');
    unsigned long port = 0ul;
    if (colon == NULL || colon == s || (size_t)(colon - s) >= sizeof ip ||
        colon[1] == '\0') {
        return -1;
    }
    memcpy(ip, s, (size_t)(colon - s));
    ip[colon - s] = '\0';
    for (const char *p = colon + 1; *p != '\0'; p++) {
        if (*p < '0' || *p > '9') {
            return -1;
        }
        port = port * 10ul + (unsigned long)(*p - '0');
        if (port > 65535ul) {
            return -1;
        }
    }
    memset(a, 0, sizeof *a);
    a->sin_family = AF_INET;
    a->sin_port = tpp_sock_htons((uint16_t)port);
    return port != 0ul && tpp_sock_inet_pton(AF_INET, ip, &a->sin_addr) == 1 ? 0 : -1;
}

int tpp_mqtt_io_dial(const char *broker) {
    struct sockaddr_in a;
    const int one = 1;
    if (split(broker, &a) != 0) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    const int fd = tpp_sock_socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        return TPP_LINK_E_IO;
    }
    const int fl = tpp_sock_fcntl(fd, TPP_SOCK_F_GETFL, 0);
    if (fl < 0 || tpp_sock_fcntl(fd, TPP_SOCK_F_SETFL, fl | TPP_SOCK_O_NONBLOCK) < 0) {
        tpp_sock_close(fd);
        return TPP_LINK_E_IO;
    }
    (void)tpp_sock_setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, (socklen_t)sizeof one);
#ifdef SO_NOSIGPIPE
    (void)tpp_sock_setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &one, (socklen_t)sizeof one);
#endif
    if (tpp_sock_connect(fd, (const struct sockaddr *)&a, (socklen_t)sizeof a) != 0 &&
        tpp_sock_errno() != TPP_SOCK_EINPROGRESS) {
        tpp_sock_close(fd);
        return TPP_LINK_E_IO;
    }
    return fd;
}

int tpp_mqtt_io_done(int fd) {
    int err = 0;
    socklen_t en = (socklen_t)sizeof err;
    const int over = tpp_sock_poll_out(fd);
    if (over == 0) {
        return 0;
    }
    return over < 0 || tpp_sock_getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &en) != 0 ||
                   err != 0
               ? -1
               : 1;
}

int32_t tpp_mqtt_io_write(tpp_mqtt_client *c) {
    int flags = 0;
#ifdef MSG_NOSIGNAL
    flags = MSG_NOSIGNAL;
#endif
    while (c->tx_off < c->tx_len) {
        const long n =
            (long)tpp_sock_send(c->fd, c->tx + c->tx_off, c->tx_len - c->tx_off, flags);
        if (n < 0) {
            const int e = tpp_sock_errno();
            if (e == TPP_SOCK_EAGAIN || e == TPP_SOCK_EWOULDBLOCK ||
                e == TPP_SOCK_ENOBUFS || e == TPP_SOCK_EINTR) {
                return TPP_LINK_OK;
            }
            return TPP_LINK_E_IO;
        }
        c->tx_off += (uint32_t)n;
    }
    return TPP_LINK_OK;
}

int32_t tpp_mqtt_io_read(tpp_mqtt_client *c) {
    if (c->rx_len >= c->cap) {
        return TPP_LINK_OK;
    }
    const long n = (long)tpp_sock_recv(c->fd, c->rx + c->rx_len, c->cap - c->rx_len, 0);
    if (n == 0) {
        return TPP_MQTT_IO_EOF;
    }
    if (n < 0) {
        const int e = tpp_sock_errno();
        return e == TPP_SOCK_EAGAIN || e == TPP_SOCK_EWOULDBLOCK || e == TPP_SOCK_EINTR
                   ? TPP_LINK_OK
                   : TPP_LINK_E_IO;
    }
    c->rx_len += (uint32_t)n;
    return TPP_LINK_OK;
}

void tpp_mqtt_io_close(int fd) {
    if (fd >= 0) {
        (void)tpp_sock_close(fd);
    }
}

void tpp_mqtt_io_sleep(int fd, tpp_os_signal *wake, int ms) {
    (void)tpp_sock_poll_wake(fd, wake, ms);
}
