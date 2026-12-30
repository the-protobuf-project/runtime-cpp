// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/sockets/posix.h
 * The sockets port for a computer (api.md section 7.1): BSD sockets under the names the
 * UDP driver uses, the tpp_sock_* calls and the TPP_SOCK_* errno names.
 * stacks/sockets/lwip.h gives the same names over lwIP; the driver source is one, and the
 * build says which header it includes by defining TPP_SOCKETS_H as the quoted path of one
 * of the two. Include this header before any other: it asks the C library for
 * POSIX.1-2008. Only macros and one inline function; no state, no allocation.
 * @ingroup link_stacks */
#ifndef TPP_LINK_PLATFORMS_STACKS_SOCKETS_POSIX_H_
#define TPP_LINK_PLATFORMS_STACKS_SOCKETS_POSIX_H_

/** The feature level that the sockets, poll and fcntl calls below need; set unless the
 * build or an earlier header chose one. */
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdint.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <sys/uio.h>
#include <unistd.h>

#include "link/platforms/os/os.h"
#include "link/platforms/os/posix/posix.h"

#ifdef __cplusplus
extern "C" {
#endif

/** socket(domain, type, protocol): a descriptor, or -1 with the error in
 * tpp_sock_errno(). */
#define tpp_sock_socket(domain, type, protocol) socket(domain, type, protocol)
/** bind(fd, address, length): 0, or -1 with the error in tpp_sock_errno(). */
#define tpp_sock_bind(fd, address, length) bind(fd, address, length)
/** connect(fd, address, length): fixes the peer of a datagram socket; 0, or -1 with the
 * error in tpp_sock_errno(). */
#define tpp_sock_connect(fd, address, length) connect(fd, address, length)
/** send(fd, data, length, flags): the bytes taken, or -1 with the error in
 * tpp_sock_errno(). */
#define tpp_sock_send(fd, data, length, flags) send(fd, data, length, flags)
/** recv(fd, buffer, length, flags): the bytes received (a datagram is cut to length, with
 * no sign of it), or -1 with the error in tpp_sock_errno(). */
#define tpp_sock_recv(fd, buffer, length, flags) recv(fd, buffer, length, flags)
/**
 * recvmsg(fd, message, flags): receives one datagram into the entries of message->msg_iov
 * (message->msg_name and msg_control are not used), the bytes received, or -1 with the
 * error in tpp_sock_errno(). A datagram longer than all the entries is cut with no sign
 * but this: the result is the bytes that were stored, so a result above the length of the
 * first entry means that a second entry (one spare byte) was reached, and the datagram
 * was longer. Zephyr: a flavour for it would map this to zsock_recvmsg(fd, message,
 * flags) of the Zephyr sockets API (struct msghdr and struct iovec as here); not written
 * yet.
 */
#define tpp_sock_recvmsg(fd, message, flags) recvmsg(fd, message, flags)
/** fcntl(fd, command, value) with TPP_SOCK_F_GETFL and TPP_SOCK_F_SETFL: the flags, or 0,
 * or -1 with the error in tpp_sock_errno(). */
#define tpp_sock_fcntl(fd, command, value) fcntl(fd, command, value)
/** close(fd): 0, or -1 with the error in tpp_sock_errno(). */
#define tpp_sock_close(fd) close(fd)
/** getsockname(fd, address, length): the local address; 0, or -1 with the error in
 * tpp_sock_errno(). */
#define tpp_sock_getsockname(fd, address, length) getsockname(fd, address, length)
/** getpeername(fd, address, length): the peer's address; 0, or -1 (ENOTCONN without a
 * peer) with the error in tpp_sock_errno(). */
#define tpp_sock_getpeername(fd, address, length) getpeername(fd, address, length)
/** getsockopt(fd, level, name, value, length): 0, or -1 with the error in
 * tpp_sock_errno(). */
#define tpp_sock_getsockopt(fd, level, name, value, length) \
    getsockopt(fd, level, name, value, length)
/** setsockopt(fd, level, name, value, length): 0, or -1 with the error in
 * tpp_sock_errno(). The MQTT client sets TCP_NODELAY and, where the system has it,
 * SO_NOSIGPIPE. */
#define tpp_sock_setsockopt(fd, level, name, value, length) \
    setsockopt(fd, level, name, value, length)
/** inet_pton(family, text, destination): 1 when text is an address of the family, else 0
 * or -1. */
#define tpp_sock_inet_pton(family, text, destination) inet_pton(family, text, destination)
/** htons(value): a 16-bit value in network byte order. */
#define tpp_sock_htons(value) htons(value)
/** ntohs(value): a 16-bit value in host byte order. */
#define tpp_sock_ntohs(value) ntohs(value)
/** The error of the call that failed last, in this thread (errno). */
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
/** Error: would block (the same number as EAGAIN on most systems). */
#define TPP_SOCK_EWOULDBLOCK EWOULDBLOCK
/** Error: the stack has no buffer for the datagram now. */
#define TPP_SOCK_ENOBUFS ENOBUFS
/** Error: the stack has no memory for the datagram now (lwIP says ENOMEM where a computer
 * says ENOBUFS, so here it is ENOBUFS again). */
#define TPP_SOCK_ENOMEM ENOBUFS
/** Error: the call was interrupted by a signal. */
#define TPP_SOCK_EINTR EINTR
/** Error: an earlier datagram was refused by the peer's host (reported on the next call).
 */
#define TPP_SOCK_ECONNREFUSED ECONNREFUSED
/** Error: the peer's host cannot be reached. */
#define TPP_SOCK_EHOSTUNREACH EHOSTUNREACH
/** Error: the peer's network cannot be reached. */
#define TPP_SOCK_ENETUNREACH ENETUNREACH

/**
 * Waits until fd can be read, or has an error to report, or timeout_ms milliseconds
 * passed (below 0: for ever; 0: do not wait). Returns 1 when the descriptor is ready, 0
 * when the time came, -1 when the call failed (the error in tpp_sock_errno();
 * TPP_SOCK_EINTR is a failure like another).
 * @param fd the socket @param timeout_ms the milliseconds to wait (below 0: for ever; 0:
 * do not wait) @return 1, 0 or -1 as above
 */
static inline int tpp_sock_poll(int fd, int timeout_ms) {
    struct pollfd p;
    p.fd = fd;
    p.events = POLLIN;
    p.revents = 0;
    int n = poll(&p, 1, timeout_ms);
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
    const int n = poll(&p, 1, 0);
    return n > 0 ? 1 : n;
}

/**
 * As tpp_sock_poll, and the wake of the application's signal (a tpp_os_signal, or NULL
 * for none) ends the wait too: one poll on both descriptors, so a wake is met at once
 * (api.md section 7.2). Returns 1 when the socket is ready or the signal was woken (it is
 * then taken out), 0 when the time came, -1 on a failure (the error in tpp_sock_errno()).
 */
#define tpp_sock_poll_wake(fd, wake, timeout_ms) tpp_os_posix_poll(fd, wake, timeout_ms)

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_PLATFORMS_STACKS_SOCKETS_POSIX_H_ */
