// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/bluetooth/nimble/notify.c tpp_bt_port_notify and
 * tpp_bt_port_disconnect: the application's task asks, the host does.
 * @ingroup link_stacks */
#include "link/platforms/stacks/bluetooth/nimble/state.h"

int32_t tpp_bt_port_notify(tpp_bt_port *port, const uint8_t *unit, uint32_t len) {
    tpp_nimble_state *s = port == NULL ? NULL : (tpp_nimble_state *)(void *)port->bytes;
    if (port == NULL || unit == NULL || len == 0u || len > TPP_BT_PORT_MAX_UNIT) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (s != tpp_nimble_current() ||
        !tpp_nimble_has(s, TPP_NIMBLE_F_CONN | TPP_NIMBLE_F_SUB) || s->from == 0u) {
        return TPP_LINK_E_BAD_STATE;
    }
    const uint16_t conn = s->conn;
    const uint8_t gen = s->gen;
    const uint16_t mtu = ble_att_mtu(conn);
    if (mtu == 0u) {
        return TPP_LINK_E_BAD_STATE; /* the connection ended meanwhile */
    }
    if (len > tpp_bt_unit(mtu, TPP_BT_PORT_MAX_UNIT)) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    struct os_mbuf *om = ble_hs_mbuf_from_flat(unit, (uint16_t)len);
    /* No buffer now is a report, not a wait. The call consumes om; NOTIFY_TX with the
     * same status is raised inside it and ignored (see port.c, 1). */
    const int rc =
        om == NULL ? BLE_HS_ENOMEM : ble_gatts_notify_custom(conn, s->from, om);
    (void)tpp_nimble_post(s, TPP_BT_NOTIFIED, gen, tpp_nimble_notified(rc), NULL, 0u);
    return TPP_LINK_OK;
}

int32_t tpp_bt_port_disconnect(tpp_bt_port *port) {
    tpp_nimble_state *s = port == NULL ? NULL : (tpp_nimble_state *)(void *)port->bytes;
    if (s == NULL || s != tpp_nimble_current() || !tpp_nimble_has(s, TPP_NIMBLE_F_CONN)) {
        return TPP_LINK_E_BAD_STATE;
    }
    return tpp_nimble_terminated(ble_gap_terminate(s->conn, BLE_ERR_REM_USER_CONN_TERM));
}
