// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/bluetooth/nimble/port.c
 * The Bluetooth port of NimBLE as ESP-IDF 6.1.0 ships it (api.md section 7.1;
 * link/drivers/bluetooth/port.h): register, bind, error and the state shared by the other
 * sources of this folder. COMPILES ONLY: nothing of it has run on a radio. What only a
 * radio can confirm (the hardware phase tests each):
 * 1. ble_gatts_notify_custom raises BLE_GAP_EVENT_NOTIFY_TX inside the call, on the
 * caller's task, with the status it returns; the port posts NOTIFIED once, from the
 *     return value, and ignores the event. That 0 means "the host accepted the packet for
 * sending" and no more is read from the source, not seen.
 * 2. What happens to a notification that the host accepted when the connection then ends
 * (dropped without a report, or an error event); NOTIFIED(0) of an old connection is
 * dropped by tpp_bt_post (generation).
 * 3. The order of BLE_GAP_EVENT_SUBSCRIBE and BLE_GAP_EVENT_MTU after CONNECT: the port
 * posts each as it comes; the binding does not depend on the order. MTU of other channels
 * than BLE_L2CAP_CID_ATT (EATT) is ignored, and EATT is assumed off. NimBLE raises
 * CONNECT of a peripheral only after it read the remote version and features, so a
 * central can finish the MTU exchange first: on_connect posts the MTU that the connection
 * has by then. A SUBSCRIBE before CONNECT is dropped: no public call of the host tells
 * whether a central enabled notifications, so it is assumed not to happen (a central that
 * cached the table could write at once).
 * 4. A SUBSCRIBE of reason TERM (the connection ends) or RESTORE (a bonded central) is
 * posted as it is, like one of reason WRITE.
 * 5. With encrypted: the first write of the CCCD on a link that is not encrypted fails
 * with "insufficient encryption", the phone then pairs, and the SUBSCRIBE event comes
 * only after encryption. Pairing is the stack's configuration (ESP-IDF 6.1.0: bonding on,
 * Just Works); the host installs its own bond store (the config store, by
 * CONFIG_BT_NIMBLE_STATIC_TO_DYNAMIC), which lives in RAM unless
 * CONFIG_BT_NIMBLE_NVS_PERSIST is set; a re-pairing with a bond that this side lost is
 * not handled.
 * 6. One write without response is one call of the access callback with one mbuf chain
 * whose packet length is the payload (no prepared writes).
 * 7. The host task's stack (CONFIG_BT_NIMBLE_HOST_TASK_STACK_SIZE) holds the
 * TPP_BT_PORT_MAX_UNIT bytes that the write callback copies; 5120 is assumed enough.
 * 8. esp_bt_controller_get_status() == ENABLED exactly after nimble_port_init: it tells
 * "the host exists" (register after it: use) from "not yet" (connect).
 * 9. The host synchronises (ble_hs_cfg.sync_cb) within TPP_NIMBLE_SYNC_MS, and legacy
 * advertising (not CONFIG_BT_NIMBLE_EXT_ADV) works from that callback.
 * 10. A connectable legacy advertisement ends with the connection, and advertising again
 * from the DISCONNECT event (or after a failed connection) starts at once.
 * 11. The mbuf pool of the host holds a notification of the largest unit, and
 * ble_att_set_preferred_mtu(max_unit + 3) is within what its L2CAP buffers take.
 * 12. nimble_port_stop ends every connection, so that DISCONNECTED is posted before it
 * returns; nimble_port_deinit then frees the host so that a later start works.
 * 13. A listener that is unregistered while the host task walks the list does no harm
 * (the entry stays valid: it is in the caller's tpp_bt_port).
 * @ingroup link_stacks */
#include "link/platforms/stacks/bluetooth/nimble/state.h"

_Static_assert(sizeof(tpp_nimble_state) <= TPP_BT_PORT_BYTES,
               "the state of the NimBLE port fits a tpp_bt_port");
_Static_assert(_Alignof(tpp_nimble_state) <= _Alignof(tpp_bt_port),
               "and is aligned by it");

static tpp_nimble_state *g_state;  ///< the singleton: the port of this stack

/** The NimBLE state, in the bytes of the port. @param port the port @return its state */
static tpp_nimble_state *state_of(tpp_bt_port *port) {
    return (tpp_nimble_state *)(void *)port->bytes;
}

tpp_nimble_state *tpp_nimble_current(void) {
    return __atomic_load_n(&g_state, __ATOMIC_ACQUIRE);
}

int32_t tpp_nimble_adopt(tpp_nimble_state *s) {
    if (s != NULL && g_state != NULL && g_state != s) {
        return TPP_LINK_E_BAD_STATE;
    }
    __atomic_store_n(&g_state, s, __ATOMIC_RELEASE);
    return TPP_LINK_OK;
}

int tpp_nimble_host_exists(void) {
    return esp_bt_controller_get_status() == ESP_BT_CONTROLLER_STATUS_ENABLED;
}

void tpp_nimble_flags(tpp_nimble_state *s, uint32_t set, uint32_t clear) {
    if (set != 0u) {
        (void)__atomic_fetch_or(&s->bits, set, __ATOMIC_SEQ_CST);
    }
    if (clear != 0u) {
        (void)__atomic_fetch_and(&s->bits, ~clear, __ATOMIC_SEQ_CST);
    }
}

int tpp_nimble_has(const tpp_nimble_state *s, uint32_t flags) {
    return (__atomic_load_n(&s->bits, __ATOMIC_SEQ_CST) & flags) == flags;
}

int32_t tpp_nimble_post(tpp_nimble_state *s, uint8_t kind, uint8_t gen, int32_t value,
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
    tpp_nimble_state *s = state_of(port);
    const uint32_t enc = encrypted != 0u ? TPP_NIMBLE_F_ENC : 0u;
    if (s->phase != TPP_NIMBLE_PHASE_NONE) {
        return (tpp_nimble_has(s, TPP_NIMBLE_F_ENC) != 0) == (enc != 0u)
                   ? TPP_LINK_OK
                   : TPP_LINK_E_BAD_STATE;
    }
    if (tpp_nimble_adopt(s) != TPP_LINK_OK) {
        return TPP_LINK_E_BAD_STATE;
    }
    s->bits = enc;
    s->error = 0;
    s->phase = TPP_NIMBLE_PHASE_RECORDED; /* connect: the table is added by start, after
                                             nimble_port_init */
    int rc = 0;
    if (tpp_nimble_host_exists()) { /* use: the application's stack, before its host task
                                       runs */
        rc = tpp_nimble_add_services(encrypted != 0u);
        if (rc == 0) {
            s->phase = TPP_NIMBLE_PHASE_ADDED;
            rc = tpp_nimble_listen(s);
        }
    }
    if (rc != 0) {
        s->error = rc;
        s->phase = TPP_NIMBLE_PHASE_NONE;
        (void)tpp_nimble_adopt(NULL);
        return TPP_LINK_E_IO;
    }
    return TPP_LINK_OK;
}

void tpp_nimble_post_mtu(tpp_nimble_state *s) {
    const uint16_t mtu = ble_att_mtu(s->conn);
    if (mtu !=
        0u) { /* 0: no connection, or the exchange has not ended and the event will say */
        (void)tpp_nimble_post(s, TPP_BT_MTU, s->gen, mtu, NULL, 0u);
    }
}

/** Posts what a central that is connected already would have posted: CONNECTED, MTU,
 * SUBSCRIBED; then the end of it if it ended meanwhile. @param s the state of the port */
static void replay(tpp_nimble_state *s) {
    if (!tpp_nimble_has(s, TPP_NIMBLE_F_CONN)) {
        return;
    }
    const uint8_t gen = s->gen;
    (void)tpp_nimble_post(s, TPP_BT_CONNECTED, gen, 0, NULL, 0u);
    tpp_nimble_post_mtu(s);
    if (tpp_nimble_has(s, TPP_NIMBLE_F_SUB)) {
        (void)tpp_nimble_post(s, TPP_BT_SUBSCRIBED, gen, 1, NULL, 0u);
    }
    if (!tpp_nimble_has(
            s, TPP_NIMBLE_F_CONN)) { /* it ended while we posted: its DISCONNECTED may
                                        have come first and been dropped */
        (void)tpp_nimble_post(s, TPP_BT_DISCONNECTED, gen, 0, NULL, 0u);
    }
}

int32_t tpp_bt_port_bind(tpp_bt_port *port, tpp_bt_sink *sink) {
    if (port == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    tpp_nimble_state *s = state_of(port);
    if (sink == NULL) { /* unbind: no callback posts after this returns */
        __atomic_store_n(&s->sink, NULL, __ATOMIC_SEQ_CST);
        while (__atomic_load_n(&s->inflight, __ATOMIC_SEQ_CST) != 0u) {
            vTaskDelay(1);
        }
        return TPP_LINK_OK;
    }
    if (s != tpp_nimble_current() || s->phase == TPP_NIMBLE_PHASE_NONE ||
        s->sink != NULL) {
        return TPP_LINK_E_BAD_STATE;
    }
    __atomic_store_n(&s->sink, sink, __ATOMIC_SEQ_CST);
    replay(s);
    return TPP_LINK_OK;
}

int32_t tpp_bt_port_error(const tpp_bt_port *port) {
    return port == NULL ? 0
                        : ((const tpp_nimble_state *)(const void *)port->bytes)->error;
}
