// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/bluetooth/zephyr/port.c
 * The Bluetooth port of Zephyr's host (api.md section 7.1;
 * link/drivers/bluetooth/port.h): register, bind, error and the state shared by the other
 * sources of this folder. COMPILES ONLY (nRF52840 DK, Zephyr 4.5.1 headers): nothing of
 * it has run on a radio or in QEMU. What only a radio can confirm (the hardware phase
 * tests each):
 *  1. bt_gatt_notify_cb returns 0 when the host took the notification and calls func once
 * when it was sent, from a thread (att.c: att_on_sent_cb); on an error it does not call
 * func. The port calls it from the system work queue, where att_pdu_alloc never waits
 * (K_NO_WAIT), and reports a refusal itself: NOTIFIED(WOULD_BLOCK) for ENOMEM, EAGAIN and
 * ENOBUFS. If the controller fails a PDU that was queued, func is not called ("Got err,
 * not calling ATT cb") and no NOTIFIED comes: a stall that the central's disconnect ends.
 * 0 and func mean "the host sent it to the controller", not that the central received it
 * (spec.md 4.6 asks no more).
 *  2. The CCC callback (cfg_changed) reports the aggregate over all connections; with
 * CONFIG_BT_MAX_CONN=1 and no bonding that is this connection's. The port asks
 *     bt_gatt_is_subscribed for the one connection it keeps, so a bonded peer with a
 * stored subscription does not count (CONFIG_BT_SETTINGS is not used).
 *  3. The callbacks (connected, disconnected, recycled, att_mtu_updated, the write and
 * the CCC) run in the host's threads, none in an interrupt, so TPP_BT_PORT_IN_ISR is not
 * defined. tpp_bt_post copies the record into the queue in two parts, the header and the
 * bytes (tpp_link_handover_put2), so it puts no buffer of 8 + TPP_BT_PORT_MAX_UNIT bytes
 * on their stack (its frame is 40 bytes at -Os on a Cortex-M4, and put2 adds 40); the
 * host's own stack sizes are the application's choice.
 *  4. bt_gatt_service_register works before and after bt_enable (CONFIG_BT_SETTINGS off,
 * CONFIG_BT_GATT_DYNAMIC_DB on), also while advertising; the host indicates a changed
 * database to a connected central. CONFIG_BT_GATT_CACHING is off (it needs PSA crypto,
 * which is not in the build).
 *  5. The local ATT MTU is MIN(BT_L2CAP_RX_MTU, CONFIG_BT_L2CAP_TX_MTU) of the host (the
 * receive MTU is CONFIG_BT_BUF_ACL_RX_SIZE less 4): the module takes it less 3 as
 * TPP_BT_PORT_MAX_UNIT, and the port reports MTU as min(tx, rx) of att_mtu_updated. The
 * host offers no call to set the MTU at run time, so tpp_bt_sink_max_unit is not used:
 * the build's MTU is the offer.
 *  6. One write without response is one call of the write method with the whole payload
 * and BT_GATT_WRITE_FLAG_CMD; prepared writes are refused (no PREPARE_WRITE perm).
 *  7. bt_disable closes the controller (the HCI driver of the nRF52840 supports it); with
 * -ENOSYS stop leaves the host enabled and connect can start again (bt_enable answers
 * EALREADY, taken as success).
 *  8. encrypted: the permissions BT_GATT_PERM_*_ENCRYPT are set in services.c and
 * compile, but pairing needs CONFIG_BT_SMP, which needs PSA crypto (mbedtls, not in this
 * build): without it register answers UNSUPPORTED for encrypted. The SMP path was never
 * configured, built or run.
 * @ingroup link_stacks */
#include <errno.h>
#include <stddef.h>

#include "link/platforms/stacks/bluetooth/zephyr/state.h"

_Static_assert(sizeof(tpp_zbt_state) <= TPP_BT_PORT_BYTES,
               "the state of the Zephyr port fits a tpp_bt_port");
_Static_assert(_Alignof(tpp_zbt_state) <= _Alignof(tpp_bt_port), "and is aligned by it");

static tpp_zbt_state *g_state;  ///< the singleton: the port of this stack
static struct k_spinlock
    /// guards the connection pointer of the state; held for a few instructions, never
    /// across a call into the host but bt_conn_ref
    g_lock;

/** The Zephyr state, in the bytes of the port. @param port the port @return its state */
static tpp_zbt_state *state_of(tpp_bt_port *port) {
    return (tpp_zbt_state *)(void *)port->bytes;
}

tpp_zbt_state *tpp_zbt_current(void) {
    return __atomic_load_n(&g_state, __ATOMIC_ACQUIRE);
}

int32_t tpp_zbt_adopt(tpp_zbt_state *s) {
    if (s != NULL && g_state != NULL && g_state != s) {
        return TPP_LINK_E_BAD_STATE;
    }
    __atomic_store_n(&g_state, s, __ATOMIC_RELEASE);
    return TPP_LINK_OK;
}

void tpp_zbt_flags(tpp_zbt_state *s, uint32_t set, uint32_t clear) {
    if (set != 0u) {
        (void)__atomic_fetch_or(&s->bits, set, __ATOMIC_SEQ_CST);
    }
    if (clear != 0u) {
        (void)__atomic_fetch_and(&s->bits, ~clear, __ATOMIC_SEQ_CST);
    }
}

int tpp_zbt_has(const tpp_zbt_state *s, uint32_t flags) {
    return (__atomic_load_n(&s->bits, __ATOMIC_SEQ_CST) & flags) == flags;
}

struct bt_conn *tpp_zbt_conn_ref(tpp_zbt_state *s) {
    const k_spinlock_key_t key = k_spin_lock(&g_lock);
    struct bt_conn *conn = s->conn != NULL ? bt_conn_ref(s->conn) : NULL;
    k_spin_unlock(&g_lock, key);
    return conn;
}

int tpp_zbt_conn_take(tpp_zbt_state *s, struct bt_conn *conn) {
    const k_spinlock_key_t key = k_spin_lock(&g_lock);
    const int taken = s->conn == NULL;
    if (taken) {
        s->conn = bt_conn_ref(conn);
        tpp_zbt_flags(s, TPP_ZBT_F_CONN, TPP_ZBT_F_SUB);
    }
    k_spin_unlock(&g_lock, key);
    return taken;
}

struct bt_conn *tpp_zbt_conn_drop(tpp_zbt_state *s, const struct bt_conn *conn) {
    struct bt_conn *mine = NULL;
    const k_spinlock_key_t key = k_spin_lock(&g_lock);
    if (s->conn != NULL && s->conn == conn) {
        mine = s->conn;
        s->conn = NULL;
        tpp_zbt_flags(s, 0u, TPP_ZBT_F_CONN | TPP_ZBT_F_SUB);
    }
    k_spin_unlock(&g_lock, key);
    return mine;
}

int32_t tpp_zbt_post(tpp_zbt_state *s, uint8_t kind, uint8_t gen, int32_t value,
                     const uint8_t *bytes, uint16_t len) {
    (void)__atomic_fetch_add(&s->inflight, 1u, __ATOMIC_SEQ_CST);
    tpp_bt_sink *sink = __atomic_load_n(&s->sink, __ATOMIC_SEQ_CST);
    const int32_t rc =
        sink != NULL ? tpp_bt_post(sink, kind, gen, value, bytes, len) : TPP_LINK_OK;
    (void)__atomic_fetch_sub(&s->inflight, 1u, __ATOMIC_SEQ_CST);
    return rc;
}

int32_t tpp_bt_port_register(tpp_bt_port *port, uint32_t encrypted) {
    if (port == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    tpp_zbt_state *s = state_of(port);
    const uint32_t enc = encrypted != 0u ? TPP_ZBT_F_ENC : 0u;
    if (s->phase != 0u) {
        return (tpp_zbt_has(s, TPP_ZBT_F_ENC) != 0) == (enc != 0u) ? TPP_LINK_OK
                                                                   : TPP_LINK_E_BAD_STATE;
    }
    if (enc != 0u && !IS_ENABLED(CONFIG_BT_SMP)) {
        return TPP_LINK_E_UNSUPPORTED; /* a link cannot be encrypted without pairing */
    }
    if (tpp_zbt_adopt(s) != TPP_LINK_OK) {
        return TPP_LINK_E_BAD_STATE;
    }
    s->bits = enc;
    s->error = 0;
    int rc = tpp_zbt_add_service(encrypted);
    if (rc == 0) {
        rc = tpp_zbt_listen();
    }
    if (rc != 0) {
        s->error = -rc;
        tpp_zbt_remove_service();
        (void)tpp_zbt_adopt(NULL);
        return TPP_LINK_E_IO;
    }
    s->phase = 1u;
    return TPP_LINK_OK;
}

/** Posts what a central that is connected already would have posted: CONNECTED, MTU,
 * SUBSCRIBED; then the end of it if it ended meanwhile. @param s the state of the port */
static void replay(tpp_zbt_state *s) {
    struct bt_conn *conn = tpp_zbt_conn_ref(s);
    if (conn == NULL) {
        return;
    }
    const uint8_t gen = s->gen;
    const uint16_t mtu = bt_gatt_get_mtu(conn);
    (void)tpp_zbt_post(s, TPP_BT_CONNECTED, gen, 0, NULL, 0u);
    if (mtu != 0u) {
        (void)tpp_zbt_post(s, TPP_BT_MTU, gen, mtu, NULL, 0u);
    }
    if (tpp_zbt_has(s, TPP_ZBT_F_SUB)) {
        (void)tpp_zbt_post(s, TPP_BT_SUBSCRIBED, gen, 1, NULL, 0u);
    }
    bt_conn_unref(conn);
    if (!tpp_zbt_has(s, TPP_ZBT_F_CONN)) { /* it ended while we posted: its DISCONNECTED
                                              may have come first and been dropped */
        (void)tpp_zbt_post(s, TPP_BT_DISCONNECTED, gen, 0, NULL, 0u);
    }
}

int32_t tpp_bt_port_bind(tpp_bt_port *port, tpp_bt_sink *sink) {
    if (port == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    tpp_zbt_state *s = state_of(port);
    if (sink == NULL) { /* unbind: no callback posts after this returns */
        __atomic_store_n(&s->sink, NULL, __ATOMIC_SEQ_CST);
        while (__atomic_load_n(&s->inflight, __ATOMIC_SEQ_CST) != 0u) {
            k_sleep(K_MSEC(1));
        }
        return TPP_LINK_OK;
    }
    if (s != tpp_zbt_current() || s->phase == 0u || s->sink != NULL) {
        return TPP_LINK_E_BAD_STATE;
    }
    __atomic_store_n(&s->sink, sink, __ATOMIC_SEQ_CST);
    replay(s);
    return TPP_LINK_OK;
}

int32_t tpp_bt_port_error(const tpp_bt_port *port) {
    return port == NULL ? 0 : ((const tpp_zbt_state *)(const void *)port->bytes)->error;
}
