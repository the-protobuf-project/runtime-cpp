// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/sockets/lwip.h
 * The sockets port for lwIP (api.md section 7.1), written against the lwIP sockets API as
 * ESP-IDF 6.1.0 ships it (LWIP_COMPAT_SOCKETS 0, so the calls are lwip_*, and
 * LWIP_POSIX_SOCKETS_IO_NAMES 0, so close and fcntl are lwip_close and lwip_fcntl): the
 * same tpp_sock_* calls and TPP_SOCK_* errno names as stacks/sockets/posix.h, so that the
 * UDP driver is one source. The build says which header the driver includes by defining
 * TPP_SOCKETS_H as the quoted path of this one. lwIP reports errors through errno, which
 * ESP-IDF keeps per task. Only macros and one inline function; no state, no allocation.
 * @ingroup link_stacks */
#ifndef TPP_LINK_PLATFORMS_STACKS_SOCKETS_LWIP_H_
#define TPP_LINK_PLATFORMS_STACKS_SOCKETS_LWIP_H_

#include <errno.h>
#include <stdint.h>

#include "link/platforms/os/os.h"
#include "lwip/sockets.h"

#ifdef __cplusplus
extern "C" {
#endif

/** lwip_socket(domain, type, protocol): a descriptor, or -1 with the error in
 * tpp_sock_errno(). */
#define tpp_sock_socket(domain, type, protocol) lwip_socket(domain, type, protocol)
/** lwip_bind(fd, address, length): 0, or -1 with the error in tpp_sock_errno(). */
#define tpp_sock_bind(fd, address, length) lwip_bind(fd, address, length)
/** lwip_connect(fd, address, length): fixes the peer of a datagram socket; 0, or -1 with
 * the error in tpp_sock_errno(). */
#define tpp_sock_connect(fd, address, length) lwip_connect(fd, address, length)
/** lwip_send(fd, data, length, flags): the bytes taken, or -1 with the error in
 * tpp_sock_errno(). */
#define tpp_sock_send(fd, data, length, flags) lwip_send(fd, data, length, flags)
/** lwip_recv(fd, buffer, length, flags): the bytes received (a datagram is cut to length,
 * with no sign of it), or -1 with the error in tpp_sock_errno(). */
#define tpp_sock_recv(fd, buffer, length, flags) lwip_recv(fd, buffer, length, flags)
/**
 * lwip_recvmsg(fd, message, flags): receives one datagram into the entries of
 * message->msg_iov (message->msg_name and msg_control are not used), the length of the
 * whole datagram on a datagram socket (lwIP as in ESP-IDF 6.1.0 copies as many bytes as
 * the entries hold, sets MSG_TRUNC in msg_flags, and still returns the full length), or
 * -1 with the error in tpp_sock_errno(). Either way a result above the length of the
 * first entry means that the datagram was longer than it, when a second entry of one byte
 * follows. Only MSG_PEEK and MSG_DONTWAIT are accepted as flags; the entries must not be
 * empty. Zephyr: a flavour for it would map this to zsock_recvmsg(fd, message, flags) of
 * the Zephyr sockets API (struct msghdr and struct iovec as here); not written yet.
 */
#define tpp_sock_recvmsg(fd, message, flags) lwip_recvmsg(fd, message, flags)
/** lwip_fcntl(fd, command, value) with TPP_SOCK_F_GETFL and TPP_SOCK_F_SETFL: the flags,
 * or 0, or -1 with the error in tpp_sock_errno(). */
#define tpp_sock_fcntl(fd, command, value) lwip_fcntl(fd, command, value)
/** lwip_close(fd): 0, or -1 with the error in tpp_sock_errno(). */
#define tpp_sock_close(fd) lwip_close(fd)
/** lwip_getsockname(fd, address, length): the local address; 0, or -1 with the error in
 * tpp_sock_errno(). */
#define tpp_sock_getsockname(fd, address, length) lwip_getsockname(fd, address, length)
/** lwip_getpeername(fd, address, length): the peer's address; 0, or -1 (ENOTCONN without
 * a peer) with the error in tpp_sock_errno(). */
#define tpp_sock_getpeername(fd, address, length) lwip_getpeername(fd, address, length)
/** lwip_getsockopt(fd, level, name, value, length): 0, or -1 with the error in
 * tpp_sock_errno(). */
#define tpp_sock_getsockopt(fd, level, name, value, length) \
    lwip_getsockopt(fd, level, name, value, length)
/** lwip_setsockopt(fd, level, name, value, length): 0, or -1 with the error in
 * tpp_sock_errno(). The MQTT client sets TCP_NODELAY. */
#define tpp_sock_setsockopt(fd, level, name, value, length) \
    lwip_setsockopt(fd, level, name, value, length)
/** lwip_inet_pton(family, text, destination): 1 when text is an address of the family,
 * else 0 or -1. */
#define tpp_sock_inet_pton(family, text, destination) \
    lwip_inet_pton(family, text, destination)
/** lwip_htons(value): a 16-bit value in network byte order. */
#define tpp_sock_htons(value) lwip_htons(value)
/** lwip_ntohs(value): a 16-bit value in host byte order. */
#define tpp_sock_ntohs(value) lwip_ntohs(value)
/** The error of the call that failed last, in this task (errno). */
#define tpp_sock_errno() errno

/** The fcntl command that reads the flags of a descriptor. */
#define TPP_SOCK_F_GETFL F_GETFL
/** The fcntl command that sets the flags of a descriptor. */
#define TPP_SOCK_F_SETFL F_SETFL
/** The flag of a descriptor that makes its calls return at once. */
#define TPP_SOCK_O_NONBLOCK O_NONBLOCK

/** Error: a non-blocking connect has started and is not done (the MQTT client's TCP
 * connection). */
#define TPP_SOCK_EINPROGRESS EINPROGRESS
/** Error: try again later. */
#define TPP_SOCK_EAGAIN EAGAIN
/** Error: would block (what lwIP answers for ERR_WOULDBLOCK and ERR_TIMEOUT). */
#define TPP_SOCK_EWOULDBLOCK EWOULDBLOCK
/** Error: the stack has no buffer for the datagram now (ERR_BUF). */
#define TPP_SOCK_ENOBUFS ENOBUFS
/** Error: the stack has no memory for the datagram now (ERR_MEM). */
#define TPP_SOCK_ENOMEM ENOMEM
/** Error: the call was interrupted (lwIP does not raise it; kept so that the driver is
 * one source). */
#define TPP_SOCK_EINTR EINTR
/** Error: the peer refused (lwIP does not raise it for a datagram socket; kept so that
 * the driver is one source). */
#define TPP_SOCK_ECONNREFUSED ECONNREFUSED
/** Error: no route to the peer (ERR_RTE). */
#define TPP_SOCK_EHOSTUNREACH EHOSTUNREACH
/** Error: the peer's network cannot be reached (lwIP does not raise it; kept so that the
 * driver is one source). */
#define TPP_SOCK_ENETUNREACH ENETUNREACH

/**
 * Waits until fd can be read, or has an error to report, or timeout_ms milliseconds
 * passed (below 0: for ever; 0: do not wait). Returns 1 when the descriptor is ready, 0
 * when the time came, -1 when the call failed (the error in tpp_sock_errno()). Needs
 * LWIP_SOCKET_POLL, which is on by default.
 * @param fd the socket @param timeout_ms the milliseconds to wait (below 0: for ever; 0:
 * do not wait) @return 1, 0 or -1 as above
 */
static inline int tpp_sock_poll(int fd, int timeout_ms) {
    struct pollfd p;
    p.fd = fd;
    p.events = POLLIN;
    p.revents = 0;
    int n = lwip_poll(&p, 1, timeout_ms);
    return n > 0 ? 1 : n;
}

/**
 * True (1) when fd can be written, or has an error to report; 0 when not yet; -1 when the
 * call failed. It never waits. On a TCP socket whose non-blocking connect was started it
 * says that the attempt is over: SO_ERROR then tells how. (getpeername does not: lwIP
 * names the peer while the connection is still opening.)
 * @param fd the socket @return 1, 0 or -1 as above
 */
static inline int tpp_sock_poll_out(int fd) {
    struct pollfd p;
    p.fd = fd;
    p.events = POLLOUT;
    p.revents = 0;
    const int n = lwip_poll(&p, 1, 0);
    return n > 0 ? 1 : n;
}

/** The longest sleep, in milliseconds, of one look at the socket while a wake signal is
 * given (-DTPP_LWIP_WAKE_SLICE_MS=...): a wake that comes during a wait ends it up to
 * this late. */
#ifndef TPP_LWIP_WAKE_SLICE_MS
#define TPP_LWIP_WAKE_SLICE_MS 10
#endif

/**
 * As tpp_sock_poll, and a wake of the application's signal (a tpp_os_signal of the task
 * that calls this, or NULL for none) ends the wait too (api.md section 7.2). lwIP has no
 * call that waits on a socket and a signal together (no select of a socket and an eventfd
 * was tried), so with a signal the wait is made of slices of TPP_LWIP_WAKE_SLICE_MS: the
 * signal is looked at before each, so a wake that came before is met at once and a wake
 * that comes during a slice ends the wait up to one slice late. Without a signal it is
 * one poll for the whole time. Returns 1 when the socket is ready or the signal was woken
 * (it is then taken out), 0 when the time came, -1 on a failure (errno).
 * @param fd the socket @param wake the signal of the task, or NULL @param timeout_ms the
 * milliseconds to wait (below 0: for ever) @return 1, 0 or -1 as above
 */
static inline int tpp_sock_poll_wake(int fd, tpp_os_signal *wake, int timeout_ms) {
    if (wake == NULL) {
        return tpp_sock_poll(fd, timeout_ms);
    }
    const uint64_t end = tpp_os_now_ms() + (uint64_t)(timeout_ms < 0 ? 0 : timeout_ms);
    for (;;) {
        if (tpp_os_signal_wait(wake, 0u) == 1) {
            return 1;
        }
        const uint64_t now = tpp_os_now_ms();
        const uint64_t left = now < end ? end - now : 0u;
        const int n = tpp_sock_poll(fd, (timeout_ms < 0 || left > TPP_LWIP_WAKE_SLICE_MS)
                                            ? TPP_LWIP_WAKE_SLICE_MS
                                            : (int)left);
        if (n != 0) {
            return n;
        }
        if (timeout_ms >= 0 && tpp_os_now_ms() >= end) {
            return 0;
        }
    }
}

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_PLATFORMS_STACKS_SOCKETS_LWIP_H_ */
