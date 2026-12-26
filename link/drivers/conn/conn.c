/* The connection of a link to a transport; see conn.h. */
#include "link/drivers/conn/conn.h"

#include <stddef.h>
#include <string.h>

/* Round n up to the alignment of the link's memory. */
static uint32_t up8(uint32_t n) {
    return (n + (TPP_LINK_ALIGN - 1u)) & ~(TPP_LINK_ALIGN - 1u);
}

/* The sizes of the four pieces of memory for one set of facts; false when the core refuses the configuration. */
static int pieces(const tpp_link_config *config, uint32_t flags, uint32_t *state, uint32_t *rx, uint32_t *tx) {
    tpp_link_config c = *config;
    c.transport_flags = flags;
    *state = tpp_link_state_size(&c);
    *tx = tpp_link_wire_unit_size(&c);
    *rx = c.max_packet + 4u;
    return *state != 0u && *tx != 0u;
}

uint32_t tpp_link_conn_memory_size(const tpp_link_config *config) {
    if (config == NULL || config->struct_size < sizeof *config) {
        return 0u;
    }
    uint32_t state = 0u, rx = 0u, tx = 0u, any = 0u;
    for (uint32_t flags = 0u; flags < 16u; flags++) { /* the largest over every set of facts: a stream needs a frame buffer */
        uint32_t s = 0u, r = 0u, t = 0u;
        if (pieces(config, flags, &s, &r, &t)) {
            any = 1u;
            state = s > state ? s : state;
            rx = r > rx ? r : rx;
            tx = t > tx ? t : tx;
        }
    }
    return any == 0u ? 0u : up8(state) + up8(rx) + 2u * up8(tx);
}

tpp_link *tpp_link_conn_link(const tpp_link_conn *conn) {
    return conn == NULL ? NULL : conn->link;
}

int32_t tpp_link_conn_begin(tpp_link_conn *conn, const tpp_link_config *config, uint32_t mtu, uint32_t flags, uint32_t (*fallback)(void *user),
                            uint32_t *missing, void *memory, uint32_t memory_len) {
    if (conn == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    memset(conn, 0, sizeof *conn);
    if (missing != NULL) {
        *missing = 0u;
    }
    if (config == NULL || memory == NULL || ((uintptr_t)memory & (TPP_LINK_ALIGN - 1u)) != 0u) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (config->struct_size < sizeof *config) {
        return TPP_LINK_E_ABI_MISMATCH;
    }
    uint32_t lacking = config->transport_flags & (TPP_LINK_T_ORDERED | TPP_LINK_T_RELIABLE) & ~flags;
    if (lacking != 0u || config->mtu > mtu) {
        if (missing != NULL) {
            *missing = lacking;
        }
        return TPP_LINK_E_UNSUPPORTED;
    }
    tpp_link_config c = *config;
    c.transport_flags = flags; /* the facts of the transport, not the requirements */
    if (c.nonce == NULL) {
        c.nonce = fallback; /* the driver's source; the core asks it for the restarts too (NULL: none, the first step refuses) */
    }
    uint32_t state = 0u, rx = 0u, tx = 0u;
    if (!pieces(&c, flags, &state, &rx, &tx)) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    uint64_t need = (uint64_t)up8(state) + up8(rx) + 2u * (uint64_t)up8(tx);
    if (need > memory_len) {
        return TPP_LINK_E_BUFFER_TOO_SMALL;
    }
    uint8_t *m = (uint8_t *)memory;
    tpp_link *link = NULL;
    int32_t rc = tpp_link_init(m, up8(state), &c, &link);
    if (rc != TPP_LINK_OK) {
        return rc;
    }
    conn->struct_size = (uint32_t)sizeof *conn;
    conn->abi_version = TPP_LINK_ABI_VERSION;
    conn->link = link;
    conn->nonce = c.nonce;
    conn->nonce_user = c.user;
    conn->pump.cfg.link = link;
    conn->pump.cfg.rx_buf = m + up8(state);
    conn->pump.cfg.rx_cap = rx;
    conn->pump.cfg.tx_buf = m + up8(state) + up8(rx);
    conn->pump.cfg.tx_cap = tx;
    conn->line = m + up8(state) + up8(rx) + up8(tx);
    conn->line_cap = tx;
    return TPP_LINK_OK;
}

void tpp_link_conn_bind(tpp_link_conn *conn, const tpp_link_transport_ops *ops, void (*close_fn)(void *state), int owned) {
    conn->struct_size = (uint32_t)sizeof *conn;
    conn->abi_version = TPP_LINK_ABI_VERSION;
    conn->ops = *ops;
    conn->close_fn = close_fn;
    conn->owned = owned != 0 ? 1u : 0u;
}

int32_t tpp_link_conn_finish(tpp_link_conn *conn) {
    tpp_host_pump_config c = conn->pump.cfg;
    c.ops = &conn->ops;
    int32_t rc = tpp_host_pump_init(&conn->pump, &c);
    if (rc != TPP_LINK_OK) {
        tpp_link_conn_close(conn);
    }
    return rc;
}

/* The last words of a link: the CLOSE, and what goes out with it, offered once each; the first refusal ends it. */
static void goodbye(tpp_link_conn *conn) {
    const tpp_host_pump_config *c = &conn->pump.cfg;
    if (conn->link == NULL || conn->pump.ops.send == NULL) {
        return;
    }
    if (conn->pump.held_len != 0u && conn->pump.ops.send(conn->pump.ops.user, c->tx_buf, conn->pump.held_len) != TPP_LINK_OK) {
        return;
    }
    if (tpp_link_close(conn->link, 0u, conn->last_ms) != TPP_LINK_OK) {
        return;
    }
    for (uint32_t i = 0u; i < 4u; i++) {
        uint32_t len = 0u;
        if (tpp_link_poll_send(conn->link, c->tx_buf, c->tx_cap, &len, conn->last_ms) != TPP_LINK_OK || len == 0u ||
            conn->pump.ops.send(conn->pump.ops.user, c->tx_buf, len) != TPP_LINK_OK) {
            return;
        }
    }
}

int32_t tpp_link_conn_fail(tpp_link_conn *conn, int32_t rc, uint32_t *missing, uint32_t lacking, int *os_error, int err) {
    if (missing != NULL) {
        *missing = lacking;
    }
    if (os_error != NULL) {
        *os_error = err;
    }
    tpp_link_conn_close(conn);
    return rc;
}

void tpp_link_conn_close(tpp_link_conn *conn) {
    if (conn == NULL || conn->struct_size == 0u) {
        return;
    }
    goodbye(conn);
    if (conn->link != NULL) {
        (void)tpp_link_deinit(conn->link);
    }
    if (conn->owned != 0u && conn->close_fn != NULL) {
        conn->close_fn(conn->slot.bytes);
    }
    memset(conn, 0, sizeof *conn);
}

int32_t tpp_link_conn_step(tpp_link_conn *conn, uint64_t now_ms, uint64_t *next_ms) {
    if (conn == NULL || conn->link == NULL || conn->pump.ops.send == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    conn->last_ms = now_ms;
    int32_t first = TPP_LINK_OK;
    if (conn->started == 0u) {
        if (conn->nonce == NULL) {
            return TPP_LINK_E_INVALID_ARGUMENT; /* a driver left the source out: nothing is started, nothing is made up */
        }
        const uint32_t nonce = conn->nonce(conn->nonce_user);
        if (nonce == 0u) {
            return TPP_LINK_E_IO; /* the source had no value: the next step asks again */
        }
        conn->started = 1u;
        first = tpp_link_transport_up(conn->link, nonce, now_ms);
    }
    int32_t rc = tpp_host_pump_step(&conn->pump, now_ms);
    if (first == TPP_LINK_OK) {
        first = rc;
    }
    if (next_ms != NULL) {
        *next_ms = tpp_host_pump_held(&conn->pump) != 0u ? now_ms + 1u : tpp_link_next_deadline(conn->link);
    }
    return first;
}
