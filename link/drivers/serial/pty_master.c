// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/serial/pty_master.c The test end of a serial line on a computer:
 * the master side of a pseudo-terminal. It needs the termios port, so only a build for a
 * computer has it. @ingroup link_serial */
#include <stddef.h>

#include "link/drivers/serial/pty.h"
#include "link/platforms/stacks/uart/termios/termios.h"
#include "tpp/link/codes.h"

int32_t tpp_host_pty_open_master(tpp_host_pty *p, const tpp_host_pty_config *cfg,
                                 char *name, uint32_t name_cap) {
    int32_t rc = tpp_host_pty_init(p, cfg);
    if (rc != TPP_LINK_OK) {
        return rc;
    }
    if (name == NULL || name_cap == 0u) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    rc = tpp_uart_termios_open_pty(&p->uart, name, name_cap);
    if (rc != TPP_LINK_OK) {
        p->last_errno = tpp_uart_error(&p->uart);
        return rc == TPP_LINK_E_IO ? TPP_LINK_E_BAD_STATE : rc;
    }
    p->fd = tpp_uart_handle(&p->uart);
    return TPP_LINK_OK;
}
