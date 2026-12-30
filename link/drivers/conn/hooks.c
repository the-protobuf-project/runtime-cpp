// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/conn/hooks.c The hooks of a conn: the table a driver gives, the
 * wait and the wake from outside; see conn.h. No core call: a program that only sleeps
 * and wakes links this alone. @ingroup link_conn */
#include <stddef.h>

#include "link/drivers/conn/conn.h"

/** The size of a hook table of the release before wake: wait is its last member, and such
 * a table is taken. */
#define HOOKS_SIZE_WITHOUT_WAKE offsetof(tpp_link_conn_hooks, wake)

void tpp_link_conn_hook(tpp_link_conn *conn, const tpp_link_conn_hooks *hooks) {
    if (conn == NULL || conn->struct_size == 0u) {
        return;
    }
    const int usable = hooks != NULL && hooks->struct_size >= HOOKS_SIZE_WITHOUT_WAKE &&
                       (hooks->abi_version >> 16) == (TPP_LINK_ABI_VERSION >> 16);
    conn->hooks = usable ? hooks : NULL;
}

int32_t tpp_link_conn_wait(tpp_link_conn *conn, uint64_t until_ms) {
    if (conn == NULL || conn->struct_size == 0u) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (conn->hooks == NULL || conn->hooks->wait == NULL) {
        return TPP_LINK_E_UNSUPPORTED;
    }
    return conn->hooks->wait(conn->slot.bytes, until_ms);
}

int32_t tpp_link_conn_wake(tpp_link_conn *conn) {
    if (conn == NULL || conn->struct_size == 0u) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    const tpp_link_conn_hooks *h = conn->hooks;
    if (h == NULL || h->struct_size < sizeof *h ||
        h->wake == NULL) { /* a table of the old size has no wake member to read */
        return TPP_LINK_E_UNSUPPORTED;
    }
    return h->wake(conn->slot.bytes);
}
