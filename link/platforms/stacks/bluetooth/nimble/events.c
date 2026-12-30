// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/bluetooth/nimble/events.c The GAP events of NimBLE turned
 * into records, and connectable advertising (connect). Host task; nothing here blocks or
 * calls Link but tpp_bt_post. @ingroup link_stacks */
#include <string.h>

#include "link/platforms/stacks/bluetooth/nimble/log.h"
#include "link/platforms/stacks/bluetooth/nimble/state.h"

int tpp_nimble_advertise(tpp_nimble_state *s) {
    uint8_t data[TPP_BT_ADV_MAX];
    int rc = ble_gap_adv_set_data(data, (int)tpp_bt_adv_data(data));
    if (rc == 0) {
        const uint32_t n = tpp_bt_scan_response(s->name, s->name_len, data);
        rc = ble_gap_adv_rsp_set_data(data, (int)n);
    }
    uint8_t own_addr_type = 0u;
    if (rc == 0) {
        rc = ble_hs_id_infer_auto(0, &own_addr_type);
    }
    if (rc == 0) {
        struct ble_gap_adv_params params;
        memset(&params, 0, sizeof params);
        params.conn_mode = BLE_GAP_CONN_MODE_UND; /* connectable, undirected */
        params.disc_mode = BLE_GAP_DISC_MODE_GEN; /* general discoverable: the Flags of
                                                     the advertising data say so */
        rc = ble_gap_adv_start(own_addr_type, NULL, BLE_HS_FOREVER, &params, NULL,
                               NULL); /* no callback: the listener sees every event */
    }
    tpp_nimble_log_advertise(rc);
    return rc == BLE_HS_EALREADY ? 0 : rc;
}

/** Connect: advertises again when nobody is connected and the port runs. @param s the
 * state of the port */
static void again(tpp_nimble_state *s) {
    if (tpp_nimble_has(s, TPP_NIMBLE_F_RUN | TPP_NIMBLE_F_SYNC) &&
        !tpp_nimble_has(s, TPP_NIMBLE_F_CONN)) {
        (void)tpp_nimble_advertise(s);
    }
}

/** GAP connect: the first central becomes the link's connection; a failed attempt, or a
 * second central, restarts advertising. @param s the state of the port
 * @param e the event */
static void on_connect(tpp_nimble_state *s, const struct ble_gap_event *e) {
    if (e->connect.status != 0) {
        again(s); /* the connection did not come about: advertising ended with the attempt
                   */
    } else if (!tpp_nimble_has(s, TPP_NIMBLE_F_CONN)) { /* one connection: a second
                                                           central is not ours */
        if (s->from == 0u) {
            (void)tpp_nimble_find_handle(s);
        }
        s->conn = e->connect.conn_handle;
        s->gen = (uint8_t)(s->gen + 1u);
        tpp_nimble_flags(s, TPP_NIMBLE_F_CONN, TPP_NIMBLE_F_SUB);
        (void)tpp_nimble_post(s, TPP_BT_CONNECTED, s->gen, 0, NULL, 0u);
        tpp_nimble_post_mtu(s); /* the host raises CONNECT late: an MTU exchange that
                                   ended before it was dropped */
    }
}

/** GAP disconnect: when it is the link's connection, posts DISCONNECTED with its reason
 * and advertises again. @param s the state of the port @param e the event */
static void on_disconnect(tpp_nimble_state *s, const struct ble_gap_event *e) {
    if (tpp_nimble_has(s, TPP_NIMBLE_F_CONN) &&
        e->disconnect.conn.conn_handle == s->conn) {
        tpp_nimble_flags(s, 0u, TPP_NIMBLE_F_CONN | TPP_NIMBLE_F_SUB);
        (void)tpp_nimble_post(s, TPP_BT_DISCONNECTED, s->gen, e->disconnect.reason, NULL,
                              0u);
        again(s);
    }
}

/** GAP subscribe: records and posts whether notifications of "from device" are on. Only
 * the subscription to "from device" of our connection counts: the Service Changed
 * indication, say, is not ours. @param s the state of the port @param e the event */
static void on_subscribe(tpp_nimble_state *s, const struct ble_gap_event *e) {
    if (tpp_nimble_has(s, TPP_NIMBLE_F_CONN) && e->subscribe.conn_handle == s->conn &&
        s->from != 0u && e->subscribe.attr_handle == s->from) {
        tpp_nimble_flags(s, e->subscribe.cur_notify != 0u ? TPP_NIMBLE_F_SUB : 0u,
                         e->subscribe.cur_notify != 0u ? 0u : TPP_NIMBLE_F_SUB);
        (void)tpp_nimble_post(s, TPP_BT_SUBSCRIBED, s->gen,
                              e->subscribe.cur_notify != 0u ? 1 : 0, NULL, 0u);
    }
}

/** The GAP event callback of NimBLE: logs the event and hands it to its handler.
 * @param event the event @param arg the state of the port @return 0 */
static int on_event(struct ble_gap_event *event, void *arg) {
    tpp_nimble_state *s = (tpp_nimble_state *)arg;
    tpp_nimble_log_event(s, event);
    switch (event->type) {
        case BLE_GAP_EVENT_CONNECT:
            on_connect(s, event);
            break;
        case BLE_GAP_EVENT_DISCONNECT:
            on_disconnect(s, event);
            break;
        case BLE_GAP_EVENT_SUBSCRIBE:
            on_subscribe(s, event);
            break;
        case BLE_GAP_EVENT_MTU:
            if (tpp_nimble_has(s, TPP_NIMBLE_F_CONN) &&
                event->mtu.conn_handle == s->conn &&
                event->mtu.channel_id == BLE_L2CAP_CID_ATT) {
                (void)tpp_nimble_post(s, TPP_BT_MTU, s->gen, event->mtu.value, NULL, 0u);
            }
            break;
        case BLE_GAP_EVENT_ADV_COMPLETE:
            again(s);
            break;
        default: /* NOTIFY_TX is ignored on purpose: notify posts NOTIFIED from the return
                    value of the call */
            break;
    }
    return 0;
}

int tpp_nimble_listen(tpp_nimble_state *s) {
    if (tpp_nimble_has(s, TPP_NIMBLE_F_LISTEN)) {
        return 0;
    }
    const int rc = ble_gap_event_listener_register(&s->listener, on_event, s);
    if (rc == 0) {
        tpp_nimble_flags(s, TPP_NIMBLE_F_LISTEN, 0u);
    }
    return rc;
}

void tpp_nimble_unlisten(tpp_nimble_state *s) {
    if (tpp_nimble_has(s, TPP_NIMBLE_F_LISTEN)) {
        (void)ble_gap_event_listener_unregister(&s->listener);
        tpp_nimble_flags(s, 0u, TPP_NIMBLE_F_LISTEN);
    }
}
