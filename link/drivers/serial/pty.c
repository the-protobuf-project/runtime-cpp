/* Pseudo-terminal serial line: opening and raw mode; the byte moving is in pty_io.c. */
#define _POSIX_C_SOURCE 200809L
#define _XOPEN_SOURCE 700
#include "link/drivers/serial/pty.h"

#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>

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

/* Set O_NONBLOCK and raw mode on fd; 0 on success. */
static int prepare(int fd) {
    int flags = fcntl(fd, F_GETFL, 0);
    if (flags < 0 || fcntl(fd, F_SETFL, flags | O_NONBLOCK) != 0) {
        return -1;
    }
    return make_raw(fd);
}

/* Reset p and take the configuration. */
static int32_t start(tpp_host_pty *p, const tpp_host_pty_config *cfg) {
    if (p == NULL || cfg == NULL || cfg->tx_buf == NULL || cfg->tx_cap == 0u || (cfg->mtu != 0u && cfg->mtu < 20u)) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    memset(p, 0, sizeof *p);
    p->fd = -1;
    p->slave_fd = -1;
    p->mtu = cfg->mtu == 0u ? TPP_HOST_PTY_DEFAULT_MTU : cfg->mtu;
    p->tx = cfg->tx_buf;
    p->tx_cap = cfg->tx_cap;
    return TPP_LINK_OK;
}

/* posix_openpt, asked again (at most eight times) while it fails with something that is no errno: when processes allocate ptys at the same moment macOS
 * refuses one of them with a negative errno and accepts the very next try. A real refusal (EMFILE, ENOENT, ...) has a positive errno and is final. */
static int open_ptmx(void) {
    int m = -1;
    for (int tries = 0; tries < 8; tries++) {
        errno = 0;
        m = posix_openpt(O_RDWR | O_NOCTTY);
        if (m >= 0 || errno > 0) {
            break;
        }
    }
    return m;
}

int32_t tpp_host_pty_open_master(tpp_host_pty *p, const tpp_host_pty_config *cfg, char *name, uint32_t name_cap) {
    int32_t rc = start(p, cfg);
    if (rc != TPP_LINK_OK) {
        return rc;
    }
    if (name == NULL || name_cap == 0u) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    int m = open_ptmx();
    if (m < 0) {
        p->last_errno = errno;
        return TPP_LINK_E_BAD_STATE;
    }
    const char *sname = NULL;
    int s = -1;
    if (grantpt(m) == 0 && unlockpt(m) == 0) {
        sname = ptsname(m);
    }
    if (sname != NULL && strlen(sname) < name_cap) {
        s = open(sname, O_RDWR | O_NOCTTY | O_NONBLOCK);
    }
    if (s < 0 || prepare(s) != 0 || prepare(m) != 0) {
        p->last_errno = errno;
        if (s >= 0) {
            close(s);
        }
        close(m);
        return sname != NULL && strlen(sname) >= name_cap ? TPP_LINK_E_BUFFER_TOO_SMALL : TPP_LINK_E_BAD_STATE;
    }
    memcpy(name, sname, strlen(sname) + 1u);
    p->fd = m;
    p->slave_fd = s;
    return TPP_LINK_OK;
}

int32_t tpp_host_pty_open_device(tpp_host_pty *p, const tpp_host_pty_config *cfg, const char *path) {
    int32_t rc = start(p, cfg);
    if (rc != TPP_LINK_OK) {
        return rc;
    }
    if (path == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    int fd = open(path, O_RDWR | O_NOCTTY | O_NONBLOCK);
    if (fd < 0 || prepare(fd) != 0) {
        p->last_errno = errno;
        if (fd >= 0) {
            close(fd);
        }
        return TPP_LINK_E_BAD_STATE;
    }
    p->fd = fd;
    return TPP_LINK_OK;
}

void tpp_host_pty_close(tpp_host_pty *p) {
    if (p == NULL) {
        return;
    }
    if (p->fd >= 0) {
        close(p->fd);
        p->fd = -1;
    }
    if (p->slave_fd >= 0) {
        close(p->slave_fd);
        p->slave_fd = -1;
    }
    p->tx_off = 0u;
    p->tx_len = 0u;
}
