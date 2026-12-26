/* Pseudo-terminal serial line: send, receive, flush and the ops; see pty.h. */
#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <string.h>
#include <unistd.h>

#include "link/drivers/serial/pty.h"

/* True for the errors that mean the other side is gone. */
static int is_hangup(int e) {
    return e == EIO || e == ENXIO || e == EPIPE;
}

int32_t tpp_host_pty_flush(tpp_host_pty *p) {
    if (p == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (p->fd < 0) {
        return TPP_LINK_E_BAD_STATE;
    }
    while (p->tx_len > 0u) {
        ssize_t n = write(p->fd, p->tx + p->tx_off, p->tx_len);
        if (n > 0 && (uint64_t)n <= p->tx_len) {
            p->tx_off += (uint32_t)n;
            p->tx_len -= (uint32_t)n;
        } else if (n < 0 && errno == EINTR) {
            continue;
        } else if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            break;
        } else if (n < 0 && is_hangup(errno)) {
            p->hangup = 1;
            p->tx_len = 0u;
        } else {
            p->last_errno = n < 0 ? errno : 0;
            return TPP_LINK_E_BAD_STATE;
        }
    }
    if (p->tx_len == 0u) {
        p->tx_off = 0u;
    }
    return TPP_LINK_OK;
}

uint32_t tpp_host_pty_pending(const tpp_host_pty *p) {
    return p == NULL ? 0u : p->tx_len;
}

/* Accept the whole unit into the tx buffer or none of it, then write what the line takes. */
static int32_t pty_send(void *user, const uint8_t *unit, uint32_t len) {
    tpp_host_pty *p = (tpp_host_pty *)user;
    if (p == NULL || unit == NULL || len == 0u || len > p->tx_cap) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (p->fd < 0) {
        return TPP_LINK_E_BAD_STATE;
    }
    int32_t rc = tpp_host_pty_flush(p);
    if (rc != TPP_LINK_OK) {
        return rc;
    }
    if (p->tx_len > p->tx_cap - len) {
        return TPP_LINK_E_WOULD_BLOCK;
    }
    if (p->tx_off > p->tx_cap - p->tx_len - len) {
        memmove(p->tx, p->tx + p->tx_off, p->tx_len);
        p->tx_off = 0u;
    }
    memcpy(p->tx + p->tx_off + p->tx_len, unit, len);
    p->tx_len += len;
    return tpp_host_pty_flush(p);
}

/* Read whatever bytes are waiting (at most cap); *len = 0 when none. A hang-up reads as no bytes and sets p->hangup. */
static int32_t pty_receive(void *user, uint8_t *buf, uint32_t cap, uint32_t *len) {
    tpp_host_pty *p = (tpp_host_pty *)user;
    if (p == NULL || len == NULL || buf == NULL || cap == 0u) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    *len = 0u;
    if (p->fd < 0) {
        return TPP_LINK_E_BAD_STATE;
    }
    int32_t rc = tpp_host_pty_flush(p);
    if (rc != TPP_LINK_OK) {
        return rc;
    }
    for (;;) {
        ssize_t n = read(p->fd, buf, cap);
        if (n > 0 && (uint64_t)n <= cap) {
            *len = (uint32_t)n;
            return TPP_LINK_OK;
        }
        if (n == 0) {
            p->hangup = 1;
            return TPP_LINK_OK;
        }
        if (n < 0 && errno == EINTR) {
            continue;
        }
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            return TPP_LINK_OK;
        }
        if (n < 0 && is_hangup(errno)) {
            p->hangup = 1;
            return TPP_LINK_OK;
        }
        p->last_errno = n < 0 ? errno : 0;
        return TPP_LINK_E_BAD_STATE;
    }
}

int32_t tpp_host_pty_ops(tpp_host_pty *p, tpp_link_transport_ops *out) {
    if (p == NULL || out == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (p->fd < 0) {
        return TPP_LINK_E_BAD_STATE;
    }
    out->struct_size = (uint32_t)sizeof(*out);
    out->abi_version = TPP_LINK_ABI_VERSION;
    out->user = p;
    out->send = pty_send;
    out->receive = pty_receive;
    out->mtu = p->mtu;
    out->flags = TPP_LINK_T_ORDERED;
    return TPP_LINK_OK;
}
