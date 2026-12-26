/* The UART port for a computer (api.md section 7.1): a tty under termios, raw 8N1 and non-blocking; see stacks/uart/uart.h. */
#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>

#include "link/platforms/os/os.h"
#include "link/platforms/stacks/uart/termios/state.h"

TPP_LINK_STATIC_ASSERT(sizeof(tpp_termios_state) <= sizeof(tpp_uart), "the state of the termios port fits a tpp_uart");

/* True for the errors that mean the other side is gone. */
static int is_hangup(int e) {
    return e == EIO || e == ENXIO || e == EPIPE;
}

/* Raw 8N1 without echo, signals or translation; reads return at once. */
static int make_raw(int fd) {
    struct termios t;
    if (tcgetattr(fd, &t) != 0) {
        return -1;
    }
    t.c_iflag &= ~(tcflag_t)(IGNBRK | BRKINT | PARMRK | ISTRIP | INLCR | IGNCR | ICRNL | IXON | IXOFF);
    t.c_oflag &= ~(tcflag_t)OPOST;
    t.c_lflag &= ~(tcflag_t)(ECHO | ECHONL | ICANON | ISIG | IEXTEN);
    t.c_cflag &= ~(tcflag_t)(CSIZE | PARENB);
    t.c_cflag |= (tcflag_t)CS8;
    t.c_cc[VMIN] = 0;
    t.c_cc[VTIME] = 0;
    return tcsetattr(fd, TCSANOW, &t);
}

int tpp_termios_prepare(int fd) {
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags < 0 || fcntl(fd, F_SETFL, flags | O_NONBLOCK) != 0) {
        return -1;
    }
    return make_raw(fd);
}

/* A closed state, as open and adopt start from. */
static tpp_termios_state *clear(tpp_uart *u) {
    memset(u, 0, sizeof *u);
    tpp_termios_state *s = tpp_termios_of(u);
    s->fd = -1;
    s->slave_fd = -1;
    return s;
}

int32_t tpp_uart_open(tpp_uart *u, const char *name) {
    if (u == NULL || name == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    tpp_termios_state *s = clear(u);
    int fd = open(name, O_RDWR | O_NOCTTY | O_NONBLOCK);
    if (fd < 0 || tpp_termios_prepare(fd) != 0) {
        s->last_errno = errno;
        if (fd >= 0) {
            close(fd);
        }
        return TPP_LINK_E_IO;
    }
    s->open = 1;
    s->fd = fd;
    s->owned = 1;
    return TPP_LINK_OK;
}

int32_t tpp_uart_adopt(tpp_uart *u, int handle) {
    struct termios t;
    int fl = handle < 0 ? -1 : fcntl(handle, F_GETFL, 0);
    if (u == NULL || fl < 0 || (fl & O_NONBLOCK) == 0 || tcgetattr(handle, &t) != 0) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    tpp_termios_state *s = clear(u);
    s->open = 1;
    s->fd = handle;
    return TPP_LINK_OK;
}

int32_t tpp_uart_read(tpp_uart *u, uint8_t *buf, uint32_t cap, uint32_t *len) {
    if (u == NULL || buf == NULL || len == NULL || cap == 0u) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    tpp_termios_state *s = tpp_termios_of(u);
    *len = 0u;
    if (!s->open) {
        return TPP_LINK_E_BAD_STATE;
    }
    for (;;) {
        ssize_t n = read(s->fd, buf, cap);
        if (n > 0 && (uint64_t)n <= cap) {
            *len = (uint32_t)n;
            return TPP_LINK_OK;
        }
        if (n == 0 || (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || is_hangup(errno)))) {
            return TPP_LINK_OK; /* nothing now; a hung-up line reads as no bytes */
        }
        if (n < 0 && errno == EINTR) {
            continue;
        }
        s->last_errno = n < 0 ? errno : 0;
        return TPP_LINK_E_IO;
    }
}

int32_t tpp_uart_write(tpp_uart *u, const uint8_t *data, uint32_t len, uint32_t *taken) {
    if (u == NULL || data == NULL || taken == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    tpp_termios_state *s = tpp_termios_of(u);
    *taken = 0u;
    if (!s->open) {
        return TPP_LINK_E_BAD_STATE;
    }
    while (*taken < len) {
        ssize_t n = write(s->fd, data + *taken, len - *taken);
        if (n > 0 && (uint64_t)n <= len - *taken) {
            *taken += (uint32_t)n;
        } else if (n < 0 && errno == EINTR) {
            continue;
        } else if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            break; /* the line is full */
        } else if (n < 0 && is_hangup(errno)) {
            *taken = len; /* the line is gone: it takes the bytes and drops them */
        } else {
            s->last_errno = n < 0 ? errno : 0;
            return TPP_LINK_E_IO;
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

int32_t tpp_uart_wait(tpp_uart *u, uint64_t until_ms) {
    if (u == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    tpp_termios_state *s = tpp_termios_of(u);
    if (!s->open) {
        return TPP_LINK_E_BAD_STATE;
    }
    struct pollfd p = {s->fd, POLLIN, 0};
    if (poll(&p, 1, timeout_of(until_ms)) < 0 && errno != EINTR) { /* a signal ends a wait early, which is allowed */
        s->last_errno = errno;
        return TPP_LINK_E_IO;
    }
    return TPP_LINK_OK;
}

void tpp_uart_close(tpp_uart *u) {
    if (u == NULL) {
        return;
    }
    tpp_termios_state *s = tpp_termios_of(u);
    if (s->open) {
        if (s->owned) {
            close(s->fd);
        }
        if (s->slave_fd >= 0) {
            close(s->slave_fd);
        }
    }
    s->open = 0;
    s->fd = -1;
    s->slave_fd = -1;
    s->owned = 0;
}

int tpp_uart_handle(const tpp_uart *u) {
    const tpp_termios_state *s = u == NULL ? NULL : (const tpp_termios_state *)(const void *)u->bytes;
    return s != NULL && s->open ? s->fd : -1;
}

int tpp_uart_error(const tpp_uart *u) {
    return u == NULL ? 0 : ((const tpp_termios_state *)(const void *)u->bytes)->last_errno;
}
