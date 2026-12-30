// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/bluetooth/btstack/events.c Optional: BTstack's own licence
   forbids commercial use without an agreement with its authors and the Pico SDK's licence
   for the radio allows it on Pico W family boards only; nothing of either is copied here.
   The callbacks of the BTstack port and the lookup of the table: they run on the task of
   BTstack's async context with its lock held, and call no Link function but tpp_bt_post.
   @ingroup link_stacks */
#include <string.h>

#include "link/platforms/stacks/bluetooth/btstack/state.h"

#define UUID16_GAP 0x1800u  ///< the 16-bit UUID of the GAP service
#define UUID16_DEVICE_NAME \
    0x2a00u  ///< the 16-bit UUID of the characteristic of the device name

_Static_assert(TPP_BTSTACK_S_UNKNOWN_CONNECTION ==
                       ERROR_CODE_UNKNOWN_CONNECTION_IDENTIFIER &&
                   TPP_BTSTACK_S_MEMORY_CAPACITY == ERROR_CODE_MEMORY_CAPACITY_EXCEEDED &&
                   TPP_BTSTACK_S_COMMAND_DISALLOWED == ERROR_CODE_COMMAND_DISALLOWED &&
                   TPP_BTSTACK_S_CONTROLLER_BUSY == ERROR_CODE_CONTROLLER_BUSY,
               "layout.h names the HCI codes of BTstack");
_Static_assert(TPP_BTSTACK_S_BUSY == BTSTACK_BUSY &&
                   TPP_BTSTACK_S_ALLOC_FAILED == BTSTACK_MEMORY_ALLOC_FAILED &&
                   TPP_BTSTACK_S_ACL_BUFFERS_FULL == BTSTACK_ACL_BUFFERS_FULL,
               "layout.h names the codes of BTstack itself");

int tpp_btstack_on_write(hci_con_handle_t con, uint16_t handle, uint16_t mode,
                         uint16_t offset, uint8_t *buffer, uint16_t size) {
    tpp_btstack_state *s = &tpp_btstack_g;
    if (handle ==
        0u) { /* execute or cancel of a prepared write: nothing is queued here */
        return 0;
    }
    if (!s->conn || con != s->con) {
        return ATT_ERROR_WRITE_NOT_PERMITTED;
    }
    if (handle != s->to_handle && handle != s->ccc_handle) {
        return ATT_ERROR_ATTRIBUTE_NOT_FOUND;
    }
    if (mode != ATT_TRANSACTION_MODE_NONE) { /* a prepared write: Link's characteristics
                                                take one unit per write */
        return ATT_ERROR_REQUEST_NOT_SUPPORTED;
    }
    if (offset != 0u) {
        return ATT_ERROR_INVALID_OFFSET;
    }
    if (handle == s->to_handle) {
        (void)tpp_btstack_post(TPP_BT_WRITE, s->gen, 0, buffer, size);
        return 0;
    }
    s->sub = (uint8_t)tpp_bt_notifications_on(buffer, size);
    (void)tpp_btstack_post(TPP_BT_SUBSCRIBED, s->gen, s->sub, NULL, 0u);
    return 0;
}

uint16_t tpp_btstack_on_read(hci_con_handle_t con, uint16_t handle, uint16_t offset,
                             uint8_t *buffer, uint16_t size) {
    (void)con;
    const tpp_btstack_state *s = &tpp_btstack_g;
    if (handle != s->name_handle || s->name_handle == 0u) {
        return 0u;
    }
    return att_read_callback_handle_blob((const uint8_t *)s->name, s->name_len, offset,
                                         buffer, size);
}

void tpp_btstack_on_att_event(uint8_t type, uint16_t channel, uint8_t *packet,
                              uint16_t size) {
    (void)channel;
    (void)size;
    tpp_btstack_state *s = &tpp_btstack_g;
    if (type != HCI_EVENT_PACKET) {
        return;
    }
    switch (hci_event_packet_get_type(packet)) {
        case ATT_EVENT_CONNECTED:
            if (!s->conn) { /* one connection: the build allows one
                               (MAX_NR_HCI_CONNECTIONS 1) */
                s->con = att_event_connected_get_handle(packet);
                s->conn = 1u;
                s->sub = 0u;
                s->pending = 0u;
                s->gen = (uint8_t)(s->gen + 1u);
                (void)tpp_btstack_post(TPP_BT_CONNECTED, s->gen, 0, NULL, 0u);
            }
            break;
        case ATT_EVENT_MTU_EXCHANGE_COMPLETE:
            if (s->conn && att_event_mtu_exchange_complete_get_handle(packet) == s->con) {
                (void)tpp_btstack_post(TPP_BT_MTU, s->gen,
                                       att_event_mtu_exchange_complete_get_MTU(packet),
                                       NULL, 0u);
            }
            break;
        default:
            break;
    }
}

void tpp_btstack_on_hci_event(uint8_t type, uint16_t channel, uint8_t *packet,
                              uint16_t size) {
    (void)channel;
    (void)size;
    tpp_btstack_state *s = &tpp_btstack_g;
    if (type != HCI_EVENT_PACKET) {
        return;
    }
    switch (hci_event_packet_get_type(packet)) {
        case BTSTACK_EVENT_STATE:
            __atomic_store_n(
                &s->working,
                btstack_event_state_get_state(packet) == HCI_STATE_WORKING ? 1u : 0u,
                __ATOMIC_RELEASE);
            break;
        case HCI_EVENT_DISCONNECTION_COMPLETE:
            if (s->conn && hci_event_disconnection_complete_get_connection_handle(
                               packet) == s->con) {
                s->pending = 0u; /* BTstack drops the request for "can send now" with the
                                    connection */
                s->sub = 0u;
                (void)tpp_btstack_post(
                    TPP_BT_DISCONNECTED, s->gen,
                    hci_event_disconnection_complete_get_reason(packet), NULL, 0u);
                __atomic_store_n(&s->conn, 0u, __ATOMIC_RELEASE);
            }
            break;
        default:
            break;
    }
}

void tpp_btstack_on_can_send(void *context) {
    (void)context;
    tpp_btstack_state *s = &tpp_btstack_g;
    if (!s->conn || !s->pending) {
        return;
    }
    s->pending = 0u;
    const uint8_t status =
        att_server_notify(s->con, s->from_handle, s->unit, s->unit_len);
    (void)tpp_btstack_post(TPP_BT_NOTIFIED, s->gen, tpp_btstack_notified(status), NULL,
                           0u);
}

/* Looks the service of Link up in the table that BTstack has, records its handles, and
 * (once) puts the handlers into BTstack's list. */
int tpp_btstack_attach(void) {
    tpp_btstack_state *s = &tpp_btstack_g;
    uint16_t start = 0u, end = 0u;
    if (!gatt_server_get_handle_range_for_service_with_uuid128(tpp_bt_uuid_service_be,
                                                               &start, &end)) {
        return TPP_BTSTACK_E_TABLE;
    }
    s->to_handle = gatt_server_get_value_handle_for_characteristic_with_uuid128(
        start, end, tpp_bt_uuid_to_device_be);
    s->from_handle = gatt_server_get_value_handle_for_characteristic_with_uuid128(
        start, end, tpp_bt_uuid_from_device_be);
    s->ccc_handle =
        gatt_server_get_client_configuration_handle_for_characteristic_with_uuid128(
            start, end, tpp_bt_uuid_from_device_be);
    if (s->to_handle == 0u || s->from_handle == 0u || s->ccc_handle == 0u) {
        return TPP_BTSTACK_E_TABLE;
    }
    s->link.write_callback = tpp_btstack_on_write;
    s->link.packet_handler = tpp_btstack_on_att_event;
    s->link.start_handle = start;
    s->link.end_handle = end;
    s->name_handle = 0u;
    uint16_t gs = 0u, ge = 0u;
    if (s->run && gatt_server_get_handle_range_for_service_with_uuid16(
                      UUID16_GAP, &gs, &ge)) { /* connect: the name is ours to serve */
        s->name_handle = gatt_server_get_value_handle_for_characteristic_with_uuid16(
            gs, ge, UUID16_DEVICE_NAME);
        s->gap.read_callback = tpp_btstack_on_read;
        s->gap.start_handle = gs;
        s->gap.end_handle = ge;
    }
    s->hci.callback = tpp_btstack_on_hci_event;
    hci_add_event_handler(&s->hci);
    if (!s->listed) {
        att_server_register_service_handler(&s->link);
        if (s->name_handle != 0u) {
            att_server_register_service_handler(&s->gap);
        }
        s->listed = 1u;
    }
    s->phase = TPP_BTSTACK_PHASE_ATTACHED;
    return 0;
}
