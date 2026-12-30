// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/serial/pty.c The serial line over a UART port: taking the
 * configuration, opening, waiting and closing; the byte moving is in pty_io.c.
 * @ingroup link_serial */
#include <string.h>

#include "link/drivers/serial/pty.h"
#include "tpp/link/codes.h"

int32_t tpp_host_pty_init(tpp_host_pty *p, const tpp_host_pty_config *cfg) {
    if (p == NULL || cfg == NULL || cfg->tx_buf == NULL || cfg->tx_cap == 0u ||
        (cfg->mtu != 0u && cfg->mtu < 20u)) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    memset(p, 0, sizeof *p);
    p->fd = -1;
    p->mtu = cfg->mtu == 0u ? TPP_HOST_PTY_DEFAULT_MTU : cfg->mtu;
    p->tx = cfg->tx_buf;
    p->tx_cap = cfg->tx_cap;
    return TPP_LINK_OK;
}

/** Take what the port did: its handle on success, its error number and BAD_STATE for a
 * refusal of the system (IO), else its own result. @param p the port @param rc the result
 * of the UART's open @return TPP_LINK_OK, BAD_STATE, or the UART's result */
static int32_t opened(tpp_host_pty *p, int32_t rc) {
    if (rc == TPP_LINK_OK) {
        p->fd = tpp_uart_handle(&p->uart);
        return TPP_LINK_OK;
    }
    p->last_errno = tpp_uart_error(&p->uart);
    return rc == TPP_LINK_E_IO ? TPP_LINK_E_BAD_STATE : rc;
}

int32_t tpp_host_pty_open_device(tpp_host_pty *p, const tpp_host_pty_config *cfg,
                                 const char *path) {
    int32_t rc = tpp_host_pty_init(p, cfg);
    if (rc != TPP_LINK_OK) {
        return rc;
    }
    return path == NULL ? TPP_LINK_E_INVALID_ARGUMENT
                        : opened(p, tpp_uart_open(&p->uart, path));
}

int32_t tpp_host_pty_use(tpp_host_pty *p, const tpp_host_pty_config *cfg, int handle) {
    int32_t rc = tpp_host_pty_init(p, cfg);
    return rc != TPP_LINK_OK ? rc : opened(p, tpp_uart_adopt(&p->uart, handle));
}

int32_t tpp_host_pty_wait(tpp_host_pty *p, uint64_t until_ms) {
    if (p == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (p->fd < 0) {
        return TPP_LINK_E_BAD_STATE;
    }
    if (tpp_uart_wait(&p->uart, until_ms) != TPP_LINK_OK) {
        p->last_errno = tpp_uart_error(&p->uart);
        return TPP_LINK_E_BAD_STATE;
    }
    return TPP_LINK_OK;
}

void tpp_host_pty_set_wake(tpp_host_pty *p, tpp_os_signal *wake) {
    if (p != NULL) {
        tpp_uart_set_wake(&p->uart, wake);
    }
}

int32_t tpp_host_pty_wake(tpp_host_pty *p) {
    if (p == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    return p->fd < 0 ? TPP_LINK_E_BAD_STATE : tpp_uart_wake(&p->uart);
}

void tpp_host_pty_close(tpp_host_pty *p) {
    if (p == NULL) {
        return;
    }
    tpp_uart_close(&p->uart);
    p->fd = -1;
    p->tx_off = 0u;
    p->tx_len = 0u;
}
