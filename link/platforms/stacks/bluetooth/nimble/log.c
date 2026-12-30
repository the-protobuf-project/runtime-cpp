// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/bluetooth/nimble/log.c The log of the NimBLE port (log.h):
 * built only with CONFIG_TPP_LINK_BT_LOG. Every line is one ESP_LOGI of values that the
 * event or one call of the host gives. @ingroup link_stacks */
#include "link/platforms/stacks/bluetooth/nimble/log.h"

#if TPP_NIMBLE_LOG
#include "esp_log.h"

static const char kTag[] = "tpp-bt";
static const unsigned kUnknown =
    255u; /* the address type of a connection that the host does not know (any more) */

/* The over-the-air address type of the peer of a connection: 0 public, 1 random, kUnknown
 * if the host has no such connection. */
static unsigned peer_type(uint16_t conn) {
    struct ble_gap_conn_desc d;
    return ble_gap_conn_find(conn, &d) == 0 ? (unsigned)d.peer_ota_addr.type : kUnknown;
}

/** The name of a GATT subscribe reason, for the log. */
static const char *subscribe_reason(uint8_t reason) {
    return reason == BLE_GAP_SUBSCRIBE_REASON_WRITE     ? "write"
           : reason == BLE_GAP_SUBSCRIBE_REASON_TERM    ? "terminated"
           : reason == BLE_GAP_SUBSCRIBE_REASON_RESTORE ? "restored"
                                                        : "other";
}

/** Logs a change of encryption with the security state of the connection. */
static void log_encryption(const struct ble_gap_event *e) {
    struct ble_gap_conn_desc d;
    if (ble_gap_conn_find(e->enc_change.conn_handle, &d) == 0) {
        ESP_LOGI(kTag,
                 "encryption: handle=%u status=%d encrypted=%u authenticated=%u "
                 "bonded=%u key_size=%u",
                 (unsigned)e->enc_change.conn_handle, e->enc_change.status,
                 (unsigned)d.sec_state.encrypted, (unsigned)d.sec_state.authenticated,
                 (unsigned)d.sec_state.bonded, (unsigned)d.sec_state.key_size);
    } else {
        ESP_LOGI(kTag, "encryption: handle=%u status=%d (no such connection)",
                 (unsigned)e->enc_change.conn_handle, e->enc_change.status);
    }
}

void tpp_nimble_log_event(const tpp_nimble_state *s, const struct ble_gap_event *e) {
    switch (e->type) {
        case BLE_GAP_EVENT_CONNECT:
            ESP_LOGI(
                kTag, "connect: handle=%u peer_addr_type=%u status=%d",
                (unsigned)e->connect.conn_handle,
                e->connect.status == 0 ? peer_type(e->connect.conn_handle) : kUnknown,
                e->connect.status);
            break;
        case BLE_GAP_EVENT_DISCONNECT:
            ESP_LOGI(kTag, "disconnect: handle=%u peer_addr_type=%u reason=0x%03x (%s)",
                     (unsigned)e->disconnect.conn.conn_handle,
                     (unsigned)e->disconnect.conn.peer_ota_addr.type,
                     (unsigned)e->disconnect.reason,
                     tpp_nimble_reason_name(e->disconnect.reason));
            break;
        case BLE_GAP_EVENT_MTU:
            ESP_LOGI(kTag, "mtu: handle=%u channel=%u value=%u",
                     (unsigned)e->mtu.conn_handle, (unsigned)e->mtu.channel_id,
                     (unsigned)e->mtu.value);
            break;
        case BLE_GAP_EVENT_SUBSCRIBE:
            ESP_LOGI(
                kTag,
                "subscribe: handle=%u attribute=%u (%s) notify=%u indicate=%u reason=%s",
                (unsigned)e->subscribe.conn_handle, (unsigned)e->subscribe.attr_handle,
                s->from != 0u && e->subscribe.attr_handle == s->from ? "from device"
                                                                     : "not ours",
                (unsigned)e->subscribe.cur_notify, (unsigned)e->subscribe.cur_indicate,
                subscribe_reason(e->subscribe.reason));
            break;
        case BLE_GAP_EVENT_ADV_COMPLETE:
            ESP_LOGI(kTag, "advertising: ended reason=%d", e->adv_complete.reason);
            break;
        case BLE_GAP_EVENT_ENC_CHANGE:
            log_encryption(e);
            break;
        case BLE_GAP_EVENT_PARING_COMPLETE: /* NimBLE's spelling */
            ESP_LOGI(kTag, "pairing: handle=%u status=%d",
                     (unsigned)e->pairing_complete.conn_handle,
                     e->pairing_complete.status);
            break;
        default:
            break;
    }
}

void tpp_nimble_log_advertise(int rc) {
    if (rc == 0) {
        ESP_LOGI(kTag, "advertising: started");
    } else if (rc == BLE_HS_EALREADY) {
        ESP_LOGI(kTag, "advertising: already running");
    } else {
        ESP_LOGI(kTag, "advertising: failed rc=%d", rc);
    }
}
#endif
