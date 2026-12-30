// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/platforms/stacks/bluetooth/zephyr/events.c The host's callbacks of the connection and of the ATT MTU: each posts one record (tpp_bt_post through tpp_zbt_post) and calls nothing else of Link. @ingroup link_stacks */
#include <errno.h>

#include "link/platforms/stacks/bluetooth/zephyr/state.h"

/** A central connected (the host's thread): ours when none is kept, as the port allows one (CONFIG_BT_MAX_CONN=1; a second is left to the host).
 * @param conn the connection @param err the host's error of the attempt, 0 when it connected */
static void on_connected(struct bt_conn *conn, uint8_t err) {
    tpp_zbt_state *s = tpp_zbt_current();
    if (s == NULL || err != 0u || !tpp_zbt_conn_take(s, conn)) {
        return;
    }
    s->gen = (uint8_t)(s->gen + 1u);
    tpp_zbt_notify_reset(s);
    (void)tpp_zbt_post(s, TPP_BT_CONNECTED, s->gen, 0, NULL, 0u);
}

/** The connection ended: no notification of it will complete. The reference of ours goes back after the record is posted. @param conn the connection
 * @param reason the HCI reason (not posted) */
static void on_disconnected(struct bt_conn *conn, uint8_t reason) {
    (void)reason;
    tpp_zbt_state *s = tpp_zbt_current();
    struct bt_conn *mine = s == NULL ? NULL : tpp_zbt_conn_drop(s, conn);
    if (mine == NULL) {
        return;
    }
    tpp_zbt_notify_reset(s);
    (void)tpp_zbt_post(s, TPP_BT_DISCONNECTED, s->gen, 0, NULL, 0u);
    bt_conn_unref(mine);
}

/** The host can advertise again (the connection object is free): connect started advertising, so it does again. Not before: the host answers ENOMEM while the object
 * is in use. */
static void on_recycled(void) {
    tpp_zbt_state *s = tpp_zbt_current();
    if (s != NULL && tpp_zbt_has(s, TPP_ZBT_F_RUN)) {
        (void)tpp_zbt_advertise(s);
    }
}

/** The callbacks of the connections, registered with the host when the program is built. */
BT_CONN_CB_DEFINE(tpp_zbt_conn_cb) = {
    .connected = on_connected,
    .disconnected = on_disconnected,
    .recycled = on_recycled,
};

/** The ATT MTU was exchanged: the unit is what both directions allow. @param conn the connection @param tx the MTU of sending @param rx the MTU of receiving */
static void on_mtu(struct bt_conn *conn, uint16_t tx, uint16_t rx) {
    tpp_zbt_state *s = tpp_zbt_current();
    struct bt_conn *mine = s == NULL ? NULL : tpp_zbt_conn_ref(s);
    if (mine != NULL) {
        if (mine == conn) {
            (void)tpp_zbt_post(s, TPP_BT_MTU, s->gen, tx < rx ? tx : rx, NULL, 0u);
        }
        bt_conn_unref(mine);
    }
}

static struct bt_gatt_cb g_gatt_cb = {.att_mtu_updated = on_mtu};   ///< the callback of GATT for the ATT MTU
static int g_listening;                                              ///< g_gatt_cb is registered

int tpp_zbt_listen(void) {
    if (!g_listening) {
        bt_gatt_cb_register(&g_gatt_cb);
        g_listening = 1;
    }
    return 0;
}
