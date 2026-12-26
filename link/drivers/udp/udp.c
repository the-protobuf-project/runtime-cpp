/* Non-blocking UDP transport to one peer; see udp.h. */
#define _POSIX_C_SOURCE 200809L
#include "link/drivers/udp/udp.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/uio.h>
#include <unistd.h>

/* Datagrams dropped or skipped inside one receive call before it reports "nothing now". */
#define SKIP_LIMIT 64

/* Fill an IPv4 address from text and a port; 0 on success. */
static int make_addr(struct sockaddr_in *a, const char *ip, uint16_t port) {
    memset(a, 0, sizeof *a);
    a->sin_family = AF_INET;
    a->sin_port = htons(port);
    return inet_pton(AF_INET, ip, &a->sin_addr) == 1 ? 0 : -1;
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
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0) {
        u->last_errno = errno;
        return TPP_LINK_E_BAD_STATE;
    }
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags < 0 || fcntl(fd, F_SETFL, flags | O_NONBLOCK) != 0 || bind(fd, (struct sockaddr *)&a, sizeof a) != 0) {
        u->last_errno = errno;
        close(fd);
        return TPP_LINK_E_BAD_STATE;
    }
    u->fd = fd;
    return TPP_LINK_OK;
}

uint16_t tpp_host_udp_port(const tpp_host_udp *u) {
    struct sockaddr_in a;
    socklen_t n = (socklen_t)sizeof a;
    if (u == NULL || u->fd < 0 || getsockname(u->fd, (struct sockaddr *)&a, &n) != 0 || a.sin_family != AF_INET) {
        return 0u;
    }
    return ntohs(a.sin_port);
}

int32_t tpp_host_udp_connect(tpp_host_udp *u, const char *peer_ip, uint16_t peer_port) {
    struct sockaddr_in a;
    if (u == NULL || peer_ip == NULL || peer_port == 0u || make_addr(&a, peer_ip, peer_port) != 0) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (u->fd < 0) {
        return TPP_LINK_E_BAD_STATE;
    }
    if (connect(u->fd, (struct sockaddr *)&a, sizeof a) != 0) {
        u->last_errno = errno;
        return TPP_LINK_E_BAD_STATE;
    }
    u->connected = 1;
    return TPP_LINK_OK;
}

void tpp_host_udp_close(tpp_host_udp *u) {
    if (u != NULL && u->fd >= 0) {
        close(u->fd);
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
    ssize_t n = send(u->fd, unit, len, 0);
    if (n >= 0) {
        return TPP_LINK_OK;
    }
    int e = errno;
    if (e == EAGAIN || e == EWOULDBLOCK || e == ENOBUFS || e == EINTR) {
        return TPP_LINK_E_WOULD_BLOCK;
    }
    if (e == ECONNREFUSED || e == EHOSTUNREACH || e == ENETUNREACH) {
        return TPP_LINK_OK;
    }
    u->last_errno = e;
    return TPP_LINK_E_BAD_STATE;
}

/* One datagram in. Empty and oversize datagrams are dropped and counted; *len = 0 when nothing is waiting. */
static int32_t udp_receive(void *user, uint8_t *buf, uint32_t cap, uint32_t *len) {
    tpp_host_udp *u = (tpp_host_udp *)user;
    if (u == NULL || len == NULL || buf == NULL || cap == 0u) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    *len = 0u;
    if (u->fd < 0) {
        return TPP_LINK_E_BAD_STATE;
    }
    for (int i = 0; i < SKIP_LIMIT; i++) {
        struct iovec iov = {buf, cap};
        struct msghdr m;
        memset(&m, 0, sizeof m);
        m.msg_iov = &iov;
        m.msg_iovlen = 1;
        ssize_t n = recvmsg(u->fd, &m, 0);
        if (n < 0) {
            int e = errno;
            if (e == EAGAIN || e == EWOULDBLOCK) {
                return TPP_LINK_OK;
            }
            if (e == EINTR || e == ECONNREFUSED || e == EHOSTUNREACH || e == ENETUNREACH) {
                continue;
            }
            u->last_errno = e;
            return TPP_LINK_E_BAD_STATE;
        }
        if ((m.msg_flags & MSG_TRUNC) != 0 || (uint64_t)n > cap) {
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
