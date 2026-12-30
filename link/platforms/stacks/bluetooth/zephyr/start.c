// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/bluetooth/zephyr/start.c Connect only: start the host and
 * advertise, and stop. A port that is only bound (Use) never calls these: the application
 * owns the host and its advertising. @ingroup link_stacks */
#include <errno.h>
#include <string.h>

#include "link/platforms/stacks/bluetooth/zephyr/state.h"

/* The advertising data: flags, and the 128-bit UUID of the service
 * (E4112112-D52A-4AB3-9147-E635778DED59, the bytes of the Bluetooth driver's layout.h).
 */
/// the Flags of the advertising data
static const uint8_t kFlags[] = {BT_LE_AD_GENERAL | BT_LE_AD_NO_BREDR};
/// the 128-bit UUID of the service
static const uint8_t kUuid[TPP_BT_UUID_BYTES] = {TPP_BT_UUID_SERVICE_LE};
/** The advertising data: kFlags and kUuid. */
static const struct bt_data kAd[] = {
    {.type = BT_DATA_FLAGS, .data_len = sizeof kFlags, .data = kFlags},
    {.type = BT_DATA_UUID128_ALL, .data_len = sizeof kUuid, .data = kUuid},
};
/// the scan response, the name: filled by start from the state's copy, which the host
/// reads when it advertises
static struct bt_data g_sd[1];

int tpp_zbt_advertise(tpp_zbt_state *s) {
    g_sd[0] = (struct bt_data){.type = BT_DATA_NAME_COMPLETE,
                               .data_len = s->name_len,
                               .data = (const uint8_t *)s->name};
    const int rc = bt_le_adv_start(BT_LE_ADV_CONN_FAST_1, kAd, ARRAY_SIZE(kAd), g_sd,
                                   ARRAY_SIZE(g_sd));
    return rc == -EALREADY ? 0 : rc;
}

int32_t tpp_bt_port_start(tpp_bt_port *port, const char *name) {
    tpp_zbt_state *s = port == NULL ? NULL : (tpp_zbt_state *)(void *)port->bytes;
    const size_t n = name == NULL ? 0u : strlen(name);
    if (s == NULL || n < 1u || n > TPP_BT_NAME_MAX) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (s != tpp_zbt_current() || s->phase == 0u || tpp_zbt_has(s, TPP_ZBT_F_RUN)) {
        return TPP_LINK_E_BAD_STATE;
    }
    memcpy(s->name, name, n);
    s->name_len = (uint8_t)n;
    int rc = bt_enable(NULL); /* synchronous without a callback */
    if (rc == 0) {
        tpp_zbt_flags(s, TPP_ZBT_F_ENABLED, 0u);
    } else if (rc == -EALREADY) {
        rc = 0; /* the application enabled it: it stays the application's to disable */
    }
    if (rc == 0) {
        tpp_zbt_flags(s, TPP_ZBT_F_RUN, 0u);
        rc = tpp_zbt_advertise(s);
    }
    if (rc != 0) {
        s->error = -rc;
        tpp_bt_port_stop(port);
        return TPP_LINK_E_IO;
    }
    return TPP_LINK_OK;
}

void tpp_bt_port_stop(tpp_bt_port *port) {
    tpp_zbt_state *s = port == NULL ? NULL : (tpp_zbt_state *)(void *)port->bytes;
    if (s == NULL || s != tpp_zbt_current()) {
        return;
    }
    const int enabled = tpp_zbt_has(s, TPP_ZBT_F_ENABLED);
    tpp_zbt_flags(
        s, 0u,
        TPP_ZBT_F_RUN); /* before the disconnect: recycled must not advertise again */
    (void)bt_le_adv_stop();
    struct bt_conn *conn = tpp_zbt_conn_ref(s);
    if (conn != NULL) {
        (void)bt_conn_disconnect(conn, BT_HCI_ERR_REMOTE_USER_TERM_CONN);
        bt_conn_unref(conn);
        for (uint32_t i = 0u; i < 200u && tpp_zbt_has(s, TPP_ZBT_F_CONN);
             i++) { /* up to 2 s for on_disconnected */
            k_sleep(K_MSEC(10));
        }
    }
    tpp_zbt_notify_cancel();
    if (enabled) {
        (void)
            bt_disable(); /* may answer ENOSYS; the host stays enabled then (port.c, 7) */
        tpp_zbt_flags(s, 0u, TPP_ZBT_F_ENABLED);
    }
}
