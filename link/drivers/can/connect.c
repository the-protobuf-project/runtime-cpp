/**
 * @file connect.c
 * The factories of the CAN driver (tpp_link_can_connect and tpp_link_can_use), the transport operations and the hooks of the conn. See can.h.
 */
#include <string.h>

#include "link/drivers/can/can.h"
#include "link/drivers/can/engine.h"
#include "tpp/link/codes.h"

TPP_LINK_STATIC_ASSERT(sizeof(tpp_link_can_state *) <= TPP_LINK_CONN_SLOT_BYTES, "the pointer to the state of the CAN driver fits the slot of a conn");

/** The state of the link that a conn holds: the slot keeps a pointer to the caller's state. */
static tpp_link_can_state *state_of(void *slot) {
    tpp_link_can_state *st;
    memcpy(&st, slot, sizeof st);
    return st;
}

static int32_t send_unit(void *user, const uint8_t *unit, uint32_t len) {
    tpp_link_can_state *st = state_of(user);
    tpp_can_drv_pass(st);
    if (len == 0u || len > st->unit) return TPP_LINK_E_INVALID_ARGUMENT;
    if (!st->up) return TPP_LINK_E_BAD_STATE;
    if (!tpp_isotp_tx_idle(&st->tx)) return TPP_LINK_E_WOULD_BLOCK;
    memcpy(st->txbuf, unit, len);
    const int32_t rc = tpp_isotp_tx_start(&st->tx, st->txbuf, len);
    tpp_can_drv_pass(st);
    return rc;
}

static int32_t receive_unit(void *user, uint8_t *buf, uint32_t cap, uint32_t *len) {
    tpp_link_can_state *st = state_of(user);
    tpp_can_drv_pass(st);
    *len = 0;
    if (st->pend_len == 0u) return TPP_LINK_OK;
    if (cap < st->pend_len) return TPP_LINK_E_BUFFER_TOO_SMALL;
    memcpy(buf, st->rxbuf, st->pend_len);
    *len = st->pend_len;
    st->pend_len = 0;
    return TPP_LINK_OK;
}

static int32_t events(void *slot, tpp_link_conn_event *ev) {
    tpp_link_can_state *st = state_of(slot);
    tpp_can_drv_pass(st);
    if (st->down_event) {
        st->down_event = 0;
        ev->kind = TPP_LINK_CONN_DOWN;
        ev->unit = 0;
        return 1;
    }
    if (st->up_event && st->up) {
        st->up_event = 0;
        ev->kind = TPP_LINK_CONN_UP;
        ev->unit = st->unit;
        return 1;
    }
    return 0;
}

static int32_t wait_hook(void *slot, uint64_t until_ms) {
    tpp_link_can_state *st = state_of(slot);
    const uint64_t due = tpp_can_drv_due(st);
    return tpp_can_wait(st->port, due < until_ms ? due : until_ms);
}

static void close_slot(void *slot) { tpp_can_close(state_of(slot)->port); }

static const tpp_link_conn_hooks kHooks = {sizeof(tpp_link_conn_hooks), TPP_LINK_ABI_VERSION, events, wait_hook, NULL};

/** Checks the options against spec.md 4.8: identifiers (they differ, 11 or 29 bits), the unit size, TX_DL, BS and STmin, the buffer. */
static int32_t check(const tpp_link_can_options *o) {
    const uint32_t unit = o != NULL && o->unit != 0u ? o->unit : TPP_LINK_CAN_DEFAULT_UNIT;
    if (o == NULL || o->port == NULL || o->state == NULL || o->buffer == NULL || o->struct_size < sizeof *o) return TPP_LINK_E_INVALID_ARGUMENT;
    if (o->buffer_len < TPP_LINK_CAN_BUFFER(unit) || tpp_isotp_check_unit(unit) != TPP_LINK_OK || tpp_isotp_check_fc(o->bs, o->stmin) != TPP_LINK_OK) return TPP_LINK_E_INVALID_ARGUMENT;
    if (tpp_isotp_check_explicit(o->tx_id, o->rx_id, (o->flags & TPP_CAN_F_EXT) != 0u ? 29 : 11) != TPP_LINK_OK) return TPP_LINK_E_INVALID_ARGUMENT;
    if ((o->flags & TPP_CAN_F_FD) == 0u && ((o->flags & TPP_CAN_F_BRS) != 0u || (o->txdl != 0u && o->txdl != 8u))) return TPP_LINK_E_INVALID_ARGUMENT;
    return TPP_LINK_OK;
}

static int32_t make(tpp_link_conn *conn, const char *name, const tpp_link_can_options *o, const tpp_link_config *config, void *memory, uint32_t memory_len) {
    uint32_t lacking = 0u;
    int32_t rc = check(o);
    if (rc != TPP_LINK_OK) {
        if (conn != NULL) memset(conn, 0, sizeof *conn);
        return rc;
    }
    if (name != NULL && (rc = tpp_can_open(o->port, name)) != TPP_LINK_OK) {
        memset(conn, 0, sizeof *conn);
        return rc;
    }
    if ((o->flags & TPP_CAN_F_FD) != 0u && (tpp_can_caps(o->port) & TPP_CAN_CAP_FD) == 0u) rc = TPP_LINK_E_UNSUPPORTED;
    if (rc == TPP_LINK_OK) rc = tpp_link_conn_begin(conn, config, o->unit != 0u ? o->unit : TPP_LINK_CAN_DEFAULT_UNIT, TPP_LINK_T_BOUNDARIES | TPP_LINK_T_ORDERED, NULL, &lacking, memory, memory_len);
    if (rc != TPP_LINK_OK) {
        if (name != NULL) tpp_can_close(o->port);
        return rc;
    }
    memset(o->state, 0, sizeof *o->state);
    if ((rc = tpp_can_drv_init(o->state, o)) == TPP_LINK_OK) {
        tpp_link_transport_ops ops = {sizeof ops, TPP_LINK_ABI_VERSION, o->state, send_unit, receive_unit, o->state->unit, TPP_LINK_T_BOUNDARIES | TPP_LINK_T_ORDERED};
        ops.user = conn->slot.bytes;
        tpp_link_can_state *st = o->state;
        memcpy(conn->slot.bytes, &st, sizeof st);
        tpp_link_conn_bind(conn, &ops, close_slot, name != NULL);
        tpp_link_conn_hook(conn, &kHooks);
        return tpp_link_conn_finish(conn);
    }
    return tpp_link_conn_fail(conn, rc, NULL, lacking, NULL, 0);
}

int32_t tpp_link_can_connect(tpp_link_conn *conn, const char *name, const tpp_link_can_options *o, const tpp_link_config *c, void *m, uint32_t n) {
    return name == NULL ? TPP_LINK_E_INVALID_ARGUMENT : make(conn, name, o, c, m, n);
}

int32_t tpp_link_can_use(tpp_link_conn *conn, const tpp_link_can_options *o, const tpp_link_config *c, void *m, uint32_t n) { return make(conn, NULL, o, c, m, n); }

int32_t tpp_link_can_fixed_ids(uint32_t own, uint32_t peer, uint32_t p, uint32_t q, uint32_t *tx_id, uint32_t *rx_id) {
    if (tx_id == NULL || rx_id == NULL || tpp_isotp_check_pair(own, peer, p, q) != TPP_LINK_OK) return TPP_LINK_E_INVALID_ARGUMENT;
    *tx_id = tpp_isotp_id_fixed(p, peer, own);
    *rx_id = tpp_isotp_id_fixed(q, own, peer);
    return TPP_LINK_OK;
}

const tpp_isotp_counters *tpp_link_can_counters(const tpp_link_conn *conn) {
    return conn == NULL || conn->hooks != &kHooks ? NULL : &state_of((void *)conn->slot.bytes)->ctr;
}
