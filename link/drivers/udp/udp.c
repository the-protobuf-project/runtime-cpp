/* Non-blocking UDP transport to one peer; see udp.h. One source for every stack: the build names the header of the sockets port (TPP_SOCKETS_H, api.md
   section 7.1: stacks/sockets/posix.h or lwip.h), which gives the tpp_sock_* calls and the TPP_SOCK_* errno names, and this file uses nothing else of the system. */
#include TPP_SOCKETS_H

#include <limits.h>
#include <string.h>

#include "link/drivers/udp/udp.h"
#include "link/platforms/os/os.h"

/* Datagrams dropped or skipped inside one receive call before it reports "nothing now". */
#define SKIP_LIMIT 64

/* Fill an IPv4 address from text and a port; 0 on success. */
static int make_addr(struct sockaddr_in *a, const char *ip, uint16_t port) {
    memset(a, 0, sizeof *a);
    a->sin_family = AF_INET;
    a->sin_port = tpp_sock_htons(port);
    return tpp_sock_inet_pton(AF_INET, ip, &a->sin_addr) == 1 ? 0 : -1;
}

int32_t tpp_host_udp_open(tpp_host_udp *u, const char *bind_ip, uint16_t port, uint32_t mtu) {
    if (u == NULL || (mtu != 0u && (mtu < 20u || mtu > TPP_HOST_UDP_MTU))) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    memset(u, 0, sizeof *u);
    u->fd = -1;
    u->mtu = mtu == 0u ? TPP_HOST_UDP_MTU : mtu;
    struct sockaddr_in a;
    if (make_addr(&a, bind_ip != NULL ? bind_ip : "127.0.0.1", port) != 0) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    int fd = tpp_sock_socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) {
        u->last_errno = tpp_sock_errno();
        return TPP_LINK_E_BAD_STATE;
    }
    int flags = tpp_sock_fcntl(fd, TPP_SOCK_F_GETFL, 0);
    if (flags < 0 || tpp_sock_fcntl(fd, TPP_SOCK_F_SETFL, flags | TPP_SOCK_O_NONBLOCK) != 0 || tpp_sock_bind(fd, (struct sockaddr *)&a, sizeof a) != 0) {
        u->last_errno = tpp_sock_errno();
        tpp_sock_close(fd);
        return TPP_LINK_E_BAD_STATE;
    }
    u->fd = fd;
    return TPP_LINK_OK;
}

uint16_t tpp_host_udp_port(const tpp_host_udp *u) {
    struct sockaddr_in a;
    socklen_t n = (socklen_t)sizeof a;
    if (u == NULL || u->fd < 0 || tpp_sock_getsockname(u->fd, (struct sockaddr *)&a, &n) != 0 || a.sin_family != AF_INET) {
        return 0u;
    }
    return tpp_sock_ntohs(a.sin_port);
}

int32_t tpp_host_udp_connect(tpp_host_udp *u, const char *peer_ip, uint16_t peer_port) {
    struct sockaddr_in a;
    if (u == NULL || peer_ip == NULL || peer_port == 0u || make_addr(&a, peer_ip, peer_port) != 0) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (u->fd < 0) {
        return TPP_LINK_E_BAD_STATE;
    }
    if (tpp_sock_connect(u->fd, (struct sockaddr *)&a, sizeof a) != 0) {
        u->last_errno = tpp_sock_errno();
        return TPP_LINK_E_BAD_STATE;
    }
    u->connected = 1;
    return TPP_LINK_OK;
}

void tpp_host_udp_close(tpp_host_udp *u) {
    if (u != NULL && u->fd >= 0) {
        tpp_sock_close(u->fd);
        u->fd = -1;
        u->connected = 0;
    }
}

/* One datagram out: OK, WOULD_BLOCK when the socket buffer is full. A refused or unreachable peer is a lost datagram. */
static int32_t udp_send(void *user, const uint8_t *unit, uint32_t len) {
    tpp_host_udp *u = (tpp_host_udp *)user;
    if (u == NULL || unit == NULL || len == 0u || len > u->mtu) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (u->fd < 0 || !u->connected) {
        return TPP_LINK_E_BAD_STATE;
    }
    ssize_t n = tpp_sock_send(u->fd, unit, len, 0);
    if (n >= 0) {
        return TPP_LINK_OK;
    }
    int e = tpp_sock_errno();
    if (e == TPP_SOCK_EAGAIN || e == TPP_SOCK_EWOULDBLOCK || e == TPP_SOCK_ENOBUFS || e == TPP_SOCK_ENOMEM || e == TPP_SOCK_EINTR) {
        return TPP_LINK_E_WOULD_BLOCK;
    }
    if (e == TPP_SOCK_ECONNREFUSED || e == TPP_SOCK_EHOSTUNREACH || e == TPP_SOCK_ENETUNREACH) {
        return TPP_LINK_OK;
    }
    u->last_errno = e;
    return TPP_LINK_E_BAD_STATE;
}

/* One datagram in. Empty and oversize datagrams are dropped and counted; *len = 0 when nothing is waiting. No stack is asked to flag a cut datagram
   (recv cuts without a word): the datagram is read straight into the caller's buffer (at most one unit of it) and one spare byte, as two entries of one
   recvmsg, and a result above the room means the datagram was longer than the room: it is dropped, never handed on cut. The spare byte lives in
   the struct, so the receive path has no array on the stack and copies nothing. */
static int32_t udp_receive(void *user, uint8_t *buf, uint32_t cap, uint32_t *len) {
    tpp_host_udp *u = (tpp_host_udp *)user;
    if (u == NULL || len == NULL || buf == NULL || cap == 0u) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    *len = 0u;
    if (u->fd < 0) {
        return TPP_LINK_E_BAD_STATE;
    }
    const uint32_t room = cap < TPP_HOST_UDP_MTU ? cap : TPP_HOST_UDP_MTU;
    struct iovec parts[2] = {{buf, room}, {&u->spare, 1u}};
    struct msghdr msg;
    memset(&msg, 0, sizeof msg);
    msg.msg_iov = parts;
    msg.msg_iovlen = 2;
    for (int i = 0; i < SKIP_LIMIT; i++) {
        ssize_t n = tpp_sock_recvmsg(u->fd, &msg, 0);
        if (n < 0) {
            int e = tpp_sock_errno();
            if (e == TPP_SOCK_EAGAIN || e == TPP_SOCK_EWOULDBLOCK) {
                return TPP_LINK_OK;
            }
            if (e == TPP_SOCK_EINTR || e == TPP_SOCK_ECONNREFUSED || e == TPP_SOCK_EHOSTUNREACH || e == TPP_SOCK_ENETUNREACH) {
                continue;
            }
            u->last_errno = e;
            return TPP_LINK_E_BAD_STATE;
        }
        if ((uint64_t)n > room) {
            u->oversize_drops++;
        } else if (n == 0) {
            u->empty_drops++;
        } else {
            *len = (uint32_t)n;
            return TPP_LINK_OK;
        }
    }
    return TPP_LINK_OK;
}

/* Milliseconds from now to until_ms, for a poll: 0 when it has come, -1 for ever (UINT64_MAX), at most INT_MAX (a wait may return early). */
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
    if (tpp_sock_poll(u->fd, timeout_of(until_ms)) < 0) {
        const int e = tpp_sock_errno();
        if (e != TPP_SOCK_EINTR) { /* a signal ends a wait early, which is allowed */
            u->last_errno = e;
            return TPP_LINK_E_BAD_STATE;
        }
    }
    return TPP_LINK_OK;
}

int32_t tpp_host_udp_ops(tpp_host_udp *u, tpp_link_transport_ops *out) {
    if (u == NULL || out == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (u->fd < 0) {
        return TPP_LINK_E_BAD_STATE;
    }
    out->struct_size = (uint32_t)sizeof(*out);
    out->abi_version = TPP_LINK_ABI_VERSION;
    out->user = u;
    out->send = udp_send;
    out->receive = udp_receive;
    out->mtu = u->mtu;
    out->flags = TPP_LINK_T_BOUNDARIES;
    return TPP_LINK_OK;
}
