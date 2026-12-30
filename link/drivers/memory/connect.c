// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/memory/connect.c The factories of the memory driver; see connect.h.
 * @ingroup link_memory */
#include "link/drivers/memory/connect.h"

#include <string.h>

#include "board.h"
#include "link/drivers/memory/wait.h"

/** The defaults: what NULL options mean. */
static const tpp_link_memory_options kDefaults = {sizeof(tpp_link_memory_options),
                                                  TPP_LINK_ABI_VERSION, NULL, NULL};

/** The signal of the options: NULL when the struct given ends before wake_signal (callers
 * of the release before ABI 1.3). @param o the options @return the signal, or NULL */
static tpp_os_signal *wake_of(const tpp_link_memory_options *o) {
    return o->struct_size >= sizeof *o ? o->wake_signal : NULL;
}

/** Close the end in the slot (the close of a conn that owns it). @param state the conn's
 * slot */
static void close_slot(void *state) {
    const tpp_memory_state *s = (const tpp_memory_state *)state;
    tpp_host_pair_close(s->pair, s->end);
}

int32_t tpp_link_memory_attach_signal(tpp_link_conn *conn, tpp_host_pair *pair,
                                      uint32_t end, int owned, tpp_os_signal *wake) {
    tpp_link_transport_ops ops;
    int32_t rc = (conn == NULL || pair == NULL) ? TPP_LINK_E_INVALID_ARGUMENT
                                                : tpp_host_pair_ops(pair, end, &ops);
    if (rc != TPP_LINK_OK) {
        return rc;
    }
    tpp_memory_state *s = (tpp_memory_state *)(void *)conn->slot.bytes;
    s->pair = pair;
    s->end = end;
    s->wake = wake;
    tpp_link_conn_bind(conn, &ops, close_slot, owned);
    if (wake != NULL) {
        tpp_link_conn_hook(
            conn, &tpp_memory_hooks); /* a wait and a wake: only where the application
                                         gave the signal they sleep on */
    }
    return TPP_LINK_OK;
}

int32_t tpp_link_memory_attach(tpp_link_conn *conn, tpp_host_pair *pair, uint32_t end,
                               int owned) {
    return tpp_link_memory_attach_signal(conn, pair, end, owned, NULL);
}

/** Both factories: the facts of the end, begin, attach, finish. @param conn the conn to
 * make @param pair the pair @param end the end of the pair, 0 or 1 @param owned non-zero
 * when the conn closes the end @param options the options, or NULL @param config the
 * link's config @param memory the caller memory @param memory_len its bytes @return
 * TPP_LINK_OK, or an error code */
static int32_t make(tpp_link_conn *conn, tpp_host_pair *pair, uint32_t end, int owned,
                    const tpp_link_memory_options *options, const tpp_link_config *config,
                    void *memory, uint32_t memory_len) {
    const tpp_link_memory_options *o = options != NULL ? options : &kDefaults;
    tpp_link_transport_ops ops;
    uint32_t lacking = 0u;
    if (o->struct_size >= TPP_LINK_MEMORY_OPTIONS_SIZE_1_2 && o->missing != NULL) {
        *o->missing = 0u;
    }
    int32_t rc = o->struct_size < TPP_LINK_MEMORY_OPTIONS_SIZE_1_2
                     ? TPP_LINK_E_ABI_MISMATCH
                 : (pair == NULL || conn == NULL) ? TPP_LINK_E_INVALID_ARGUMENT
                                                  : tpp_host_pair_ops(pair, end, &ops);
    if (rc != TPP_LINK_OK) {
        if (conn != NULL) {
            memset(conn, 0, sizeof *conn);
        }
        return rc;
    }
    rc = tpp_link_conn_begin(conn, config, ops.mtu, ops.flags, TPP_BOARD_NONCE, &lacking,
                             memory, memory_len);
    if (rc != TPP_LINK_OK) {
        if (o->missing != NULL) {
            *o->missing = lacking;
        }
        return rc;
    }
    rc = tpp_link_memory_attach_signal(conn, pair, end, owned, wake_of(o));
    return rc != TPP_LINK_OK ? tpp_link_conn_fail(conn, rc, o->missing, 0u, NULL, 0)
                             : tpp_link_conn_finish(conn);
}

int32_t tpp_link_memory_connect(tpp_link_conn *conn, tpp_host_pair *pair, uint32_t end,
                                const tpp_link_memory_options *options,
                                const tpp_link_config *config, void *memory,
                                uint32_t memory_len) {
    return make(conn, pair, end, 1, options, config, memory, memory_len);
}

int32_t tpp_link_memory_use(tpp_link_conn *conn, tpp_host_pair *pair, uint32_t end,
                            const tpp_link_memory_options *options,
                            const tpp_link_config *config, void *memory,
                            uint32_t memory_len) {
    return make(conn, pair, end, 0, options, config, memory, memory_len);
}
