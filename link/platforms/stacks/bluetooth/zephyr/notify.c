// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/bluetooth/zephyr/notify.c
 * The notification of "from device" and the disconnect. A notification is sent from the
 * system work queue, not from the application's thread: bt_gatt_notify_cb takes a buffer
 * from the ATT pool and waits for one for ever when called from an application thread
 * (att.c), while the system work queue's thread asks without waiting. So notify copies
 * the unit into one buffer here (one notification is in flight at a time: Link's binding
 * offers the next after NOTIFIED) and submits the item.
 * @ingroup link_stacks */
#include <errno.h>
#include <string.h>

#include "link/platforms/stacks/bluetooth/zephyr/state.h"

/// the unit being sent: the host reads it until the PDU is built, within the handler
static uint8_t g_unit[TPP_BT_PORT_MAX_UNIT];
static uint32_t g_len;  ///< the bytes of g_unit
/// 1 from submit until the completion or the failure
static uint32_t g_busy;
/// the work item that sends the notification on the system work queue
static struct k_work g_work;
static int g_work_ready;  ///< g_work is initialised

int32_t tpp_zbt_notified(int rc) {
    static const int32_t busy[] = {-ENOMEM, -EAGAIN, -ENOBUFS};
    return tpp_bt_notified(rc, busy, (uint32_t)ARRAY_SIZE(busy));
}

/** The host sent the notification to the controller (att_on_sent_cb, a thread; never
 * called on an error): posts NOTIFIED. @param conn unused
 * @param user_data the state of the port */
static void sent(struct bt_conn *conn, void *user_data) {
    (void)conn;
    tpp_zbt_state *s = (tpp_zbt_state *)user_data;
    if (s == tpp_zbt_current() &&
        __atomic_exchange_n(&g_busy, 0u, __ATOMIC_SEQ_CST) != 0u) {
        (void)tpp_zbt_post(s, TPP_BT_NOTIFIED, s->notify_gen, TPP_LINK_OK, NULL, 0u);
    }
}

/** The handler of g_work, on the system work queue: builds and queues the PDU; a refusal
 * is reported here, as the host calls back only on success. @param work unused */
static void handler(struct k_work *work) {
    (void)work;
    tpp_zbt_state *s = tpp_zbt_current();
    struct bt_conn *conn = s == NULL ? NULL : tpp_zbt_conn_ref(s);
    if (conn == NULL) { /* the connection ended: nothing follows */
        (void)__atomic_exchange_n(&g_busy, 0u, __ATOMIC_SEQ_CST);
        return;
    }
    struct bt_gatt_notify_params params = {.attr = tpp_zbt_from_attr(),
                                           .data = g_unit,
                                           .len = (uint16_t)g_len,
                                           .func = sent,
                                           .user_data = s};
    const int rc = bt_gatt_notify_cb(conn, &params);
    bt_conn_unref(conn);
    if (rc != 0) {
        const int32_t code = tpp_zbt_notified(rc);
        if (rc == -ENOTCONN || rc == -EINVAL) { /* the connection went, or the
                                                   subscription: no record follows */
            (void)__atomic_exchange_n(&g_busy, 0u, __ATOMIC_SEQ_CST);
        } else if (__atomic_exchange_n(&g_busy, 0u, __ATOMIC_SEQ_CST) != 0u) {
            (void)tpp_zbt_post(s, TPP_BT_NOTIFIED, s->notify_gen, code, NULL, 0u);
        }
    }
}

int tpp_zbt_notify_begin(tpp_zbt_state *s, const uint8_t *unit, uint32_t len) {
    uint32_t expected = 0u;
    if (!__atomic_compare_exchange_n(&g_busy, &expected, 1u, 0, __ATOMIC_SEQ_CST,
                                     __ATOMIC_SEQ_CST)) {
        return 0;
    }
    if (!g_work_ready) {
        k_work_init(&g_work, handler);
        g_work_ready = 1;
    }
    memcpy(g_unit, unit, len);
    g_len = len;
    s->notify_gen = s->gen;
    if (k_work_submit(&g_work) < 0) {
        (void)__atomic_exchange_n(&g_busy, 0u, __ATOMIC_SEQ_CST);
        return 0;
    }
    return 1;
}

void tpp_zbt_notify_reset(tpp_zbt_state *s) {
    (void)s;
    (void)__atomic_exchange_n(&g_busy, 0u, __ATOMIC_SEQ_CST);
}

void tpp_zbt_notify_cancel(void) {
    if (g_work_ready) {
        struct k_work_sync sync;
        (void)k_work_cancel_sync(&g_work, &sync);
    }
    (void)__atomic_exchange_n(&g_busy, 0u, __ATOMIC_SEQ_CST);
}

int32_t tpp_bt_port_notify(tpp_bt_port *port, const uint8_t *unit, uint32_t len) {
    tpp_zbt_state *s = port == NULL ? NULL : (tpp_zbt_state *)(void *)port->bytes;
    if (s == NULL || unit == NULL || len == 0u || len > TPP_BT_PORT_MAX_UNIT) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (s != tpp_zbt_current() || !tpp_zbt_has(s, TPP_ZBT_F_CONN | TPP_ZBT_F_SUB)) {
        return TPP_LINK_E_BAD_STATE;
    }
    struct bt_conn *conn = tpp_zbt_conn_ref(s);
    if (conn == NULL) {
        return TPP_LINK_E_BAD_STATE;
    }
    const uint32_t room =
        (uint32_t)bt_gatt_get_mtu(conn) - 3u; /* the ATT header of a notification */
    bt_conn_unref(conn);
    if (len > room) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    return tpp_zbt_notify_begin(s, unit, len) ? TPP_LINK_OK : TPP_LINK_E_BAD_STATE;
}

int32_t tpp_bt_port_disconnect(tpp_bt_port *port) {
    tpp_zbt_state *s = port == NULL ? NULL : (tpp_zbt_state *)(void *)port->bytes;
    struct bt_conn *conn =
        (s != NULL && s == tpp_zbt_current()) ? tpp_zbt_conn_ref(s) : NULL;
    if (conn == NULL) {
        return TPP_LINK_E_BAD_STATE;
    }
    const int rc = bt_conn_disconnect(
        conn, BT_HCI_ERR_REMOTE_USER_TERM_CONN); /* the host calls on_disconnected, which
                                                    posts DISCONNECTED */
    bt_conn_unref(conn);
    return rc == 0 ? TPP_LINK_OK
                   : (rc == -ENOTCONN ? TPP_LINK_E_BAD_STATE : TPP_LINK_E_IO);
}
