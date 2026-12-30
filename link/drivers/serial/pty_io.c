// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/serial/pty_io.c Serial line over a UART port: send, receive, flush
 * and the ops; see pty.h. @ingroup link_serial */
#include <string.h>

#include "link/drivers/serial/pty.h"
#include "tpp/link/codes.h"

int32_t tpp_host_pty_flush(tpp_host_pty *p) {
    if (p == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (p->fd < 0) {
        return TPP_LINK_E_BAD_STATE;
    }
    if (p->tx_len > 0u) { /* the port takes what the line takes; the rest waits */
        uint32_t taken = 0u;
        int32_t rc = tpp_uart_write(&p->uart, p->tx + p->tx_off, p->tx_len, &taken);
        if (taken > p->tx_len) {
            taken = p->tx_len;
        }
        p->tx_off += taken;
        p->tx_len -= taken;
        if (rc != TPP_LINK_OK) {
            p->last_errno = tpp_uart_error(&p->uart);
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

/** Accept the whole unit into the tx buffer or none of it, then write what the line
 * takes. @param user the port @param unit the unit @param len its bytes @return
 * TPP_LINK_OK, WOULD_BLOCK when the buffer has no room, or an error code */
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

/** Read whatever bytes are waiting (at most cap); *len = 0 when none. A hang-up reads as
 * no bytes. @param user the port @param buf receives the bytes @param cap its bytes
 * @param len receives their count @return TPP_LINK_OK, or an error code */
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
    if (tpp_uart_read(&p->uart, buf, cap, len) != TPP_LINK_OK) {
        *len = 0u;
        p->last_errno = tpp_uart_error(&p->uart);
        return TPP_LINK_E_BAD_STATE;
    }
    return TPP_LINK_OK;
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
