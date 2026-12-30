// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/os/posix/os.c The posix OS port: CLOCK_MONOTONIC and a self-pipe;
 * see os.h and posix.h. It uses no call that QNX lacks. @ingroup link_os */
/// Asks the C library for the interfaces of POSIX.1-2008.
#define _POSIX_C_SOURCE                                                              \
    200809L /* clock_gettime, poll, fcntl: the file is built as strict C11.          \
               NOLINT(bugprone-reserved-identifier,cert-dcl37-c,cert-dcl51-cpp): the \
               name is that of POSIX */
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <stddef.h>
#include <time.h>
#include <unistd.h>

#include "link/platforms/os/os.h"
#include "link/platforms/os/posix/posix.h"
#include "tpp/link.h"

/** The state of a signal: both ends of a pipe, each stored plus one so that a zeroed
 * signal holds no descriptor. */
typedef struct posix_signal {
    int32_t read_end1;   ///< the read end of the pipe plus one; 0: none
    int32_t write_end1;  ///< the write end of the pipe plus one; 0: none
} posix_signal;

_Static_assert(sizeof(posix_signal) <= TPP_OS_SIGNAL_BYTES,
               "the posix signal fits the caller's storage");
_Static_assert(_Alignof(posix_signal) <= _Alignof(tpp_os_signal),
               "the posix signal is aligned by the union");

uint64_t tpp_os_now_ms(void) {
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) {
        return 0u;
    }
    return (uint64_t)ts.tv_sec * 1000u + (uint64_t)ts.tv_nsec / 1000000u;
}

/** The state of s, or NULL when it holds no pipe. @param s the signal @return its state,
 * or NULL */
static posix_signal *open_state(const tpp_os_signal *s) {
    posix_signal *p = (posix_signal *)(void *)s->bytes;
    return p->read_end1 > 0 && p->write_end1 > 0 ? p : NULL;
}

/** Non-blocking and close-on-exec on one descriptor. @param fd the descriptor @return 1
 * when both are set, else 0 */
static int prepare(int fd) {
    int fl = fcntl(fd, F_GETFL);
    int fdfl = fcntl(fd, F_GETFD);
    return fl != -1 && fdfl != -1 && fcntl(fd, F_SETFL, fl | O_NONBLOCK) != -1 &&
           fcntl(fd, F_SETFD, fdfl | FD_CLOEXEC) != -1;
}

int32_t tpp_os_signal_init(tpp_os_signal *s) {
    if (s == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    posix_signal *p = (posix_signal *)(void *)s->bytes;
    int fds[2];
    p->read_end1 = p->write_end1 = 0;
    if (pipe(fds) != 0) {
        return TPP_LINK_E_IO;
    }
    if (!prepare(fds[0]) || !prepare(fds[1])) {
        (void)close(fds[0]);
        (void)close(fds[1]);
        return TPP_LINK_E_IO;
    }
    p->read_end1 = fds[0] + 1;
    p->write_end1 = fds[1] + 1;
    return TPP_LINK_OK;
}

void tpp_os_signal_deinit(tpp_os_signal *s) {
    if (s == NULL) {
        return;
    }
    posix_signal *p = open_state(s);
    if (p != NULL) {
        (void)close(p->read_end1 - 1);
        (void)close(p->write_end1 - 1);
    }
    for (size_t i = 0u; i < sizeof s->bytes; i++) {
        s->bytes[i] = 0u;
    }
}

int tpp_os_posix_signal_fd(const tpp_os_signal *s) {
    const posix_signal *p = s == NULL ? NULL : open_state(s);
    return p == NULL ? -1 : p->read_end1 - 1;
}

/** Takes every kept byte out of the pipe, so that wakes coalesce. @param fd the read end
 * of the pipe */
static void drain(int fd) {
    uint8_t buf[16];
    ssize_t n;
    do {
        n = read(fd, buf, sizeof buf);
    } while (n > 0 || (n < 0 && errno == EINTR));
}

int32_t tpp_os_signal_wait(tpp_os_signal *s, uint64_t until_ms) {
    if (s == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    posix_signal *p = open_state(s);
    if (p == NULL) {
        return TPP_LINK_E_BAD_STATE;
    }
    for (;;) {
        int timeout = -1;
        if (until_ms != UINT64_MAX) {
            const uint64_t now = tpp_os_now_ms();
            if (now >= until_ms) {
                return 0;
            }
            timeout =
                until_ms - now > (uint64_t)INT_MAX ? INT_MAX : (int)(until_ms - now);
        }
        struct pollfd pfd = {p->read_end1 - 1, POLLIN, 0};
        const int n = poll(&pfd, 1, timeout);
        if (n > 0) {
            drain(pfd.fd);
            return 1;
        }
        if (n < 0 && errno != EINTR) {
            return TPP_LINK_E_IO;
        }
    }
}

int tpp_os_posix_poll(int fd, tpp_os_signal *s, int timeout_ms) {
    const int wake_fd = tpp_os_posix_signal_fd(
        s); /* -1 for no signal: poll skips an entry with a negative descriptor */
    struct pollfd pfd[2] = {{fd, POLLIN, 0}, {wake_fd, POLLIN, 0}};
    const int n = poll(pfd, 2, timeout_ms);
    if (n > 0 && (pfd[1].revents & POLLIN) != 0) {
        drain(wake_fd); /* the wake ends this wait: it is taken, and a wake that comes
                           after the drain is kept for the next one */
    }
    return n > 0 ? 1 : n;
}

void tpp_os_signal_wake(tpp_os_signal *s) {
    posix_signal *p = s == NULL ? NULL : open_state(s);
    if (p == NULL) {
        return;
    }
    const uint8_t one = 1u;
    ssize_t n;
    do {
        n = write(p->write_end1 - 1, &one,
                  1u); /* a full pipe (EAGAIN) already holds a wake: they coalesce */
    } while (n < 0 && errno == EINTR);
}

void tpp_os_signal_wake_from_isr(tpp_os_signal *s) {
    tpp_os_signal_wake(s);
}
