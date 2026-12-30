// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/bluetooth/btstack/port.c
 * The Bluetooth port of BTstack as the Pico SDK 2.3.1 ships it, over the CYW43439 of the
 * Pico 2 W (api.md section 7.1; link/drivers/bluetooth/port.h): register, bind, error,
 * notify, disconnect and the lock. Licence: BTstack's own licence forbids commercial use
 * without an agreement with its authors and the Pico SDK's licence for the radio allows
 * it on Pico W family boards only, so this target is optional, nothing else of Link
 * depends on it, and none of their lines are copied here.
 *
 * How BTstack is called: it is not thread-safe and runs on the task of the async context
 * of cyw43_arch (btstack_run_loop_async_context over async_context_freertos). Its
 * callbacks run on that task with the context's lock held; every call of this port from
 * another task (the application's) takes that lock with
 * async_context_acquire_lock_blocking and gives it back (tpp_btstack_lock), and calls
 * BTstack inside it. So a call can wait for one unit of the context's own work.
 *
 * COMPILES ONLY: nothing of it has run on a radio. What only a Pico 2 W can confirm (the
 * hardware phase tests each):
 * 1. att_server_register_service_handler delivers the writes to our handle ranges (also
 * the CCC of "from device") and the ATT events to every handler, with the lock held.
 * 2. A bonded central's restored CCC value arrives as a write after the
 * ATT_EVENT_CONNECTED; one that arrives earlier is refused.
 * 3. att_server_request_to_send_notification may call back before it returns (the port is
 * ready for that) and the request is dropped with the connection.
 * 4. BTstack advertises again by itself after a disconnect while
 * gap_advertisements_enable(1) holds, and with one HCI connection (MAX_NR_HCI_CONNECTIONS
 * 1).
 * 5. The write callback sees one write without response as one call with the payload, up
 * to ATT_MTU - 3 bytes, with HCI_ACL_PAYLOAD_SIZE of btstack_config.h big enough.
 * 6. With encrypted: WRITE_ENCRYPTED on the characteristic and on its CCC (the tool
 * copies the permission to it) refuses the first CCC write of an unencrypted link, the
 * phone pairs (Just Works: no input, no output), and the write is repeated; sm_init and
 * the bonding store (TLV on flash) work.
 * 7. cyw43_arch_init brings up the CYW43439 and the HCI transport within
 * TPP_BTSTACK_START_MS (the firmware download takes seconds) and then reports
 * HCI_STATE_WORKING.
 * 8. Use: att_server_init ran with a table that holds the service of Link (the SDK's
 * tool, same UUIDs) before register; "encrypted" there is the table's own property: the
 *     port cannot read it and answers OK.
 * 9. Stop then start again: cyw43_arch_deinit and cyw43_arch_init bring BTstack back (its
 * handler lists keep our entries).
 * 10. Waiting for the lock for one unit of work of the context (a Wi-Fi packet, a flash
 * write of the bonding store) is short enough for the application's task.
 * @ingroup link_stacks */
#include "link/platforms/stacks/bluetooth/btstack/state.h"

#include <string.h>

#include "pico/async_context.h"
#include "pico/cyw43_arch.h"

_Static_assert(TPP_BT_PORT_MAX_UNIT + 3u + 4u <= HCI_ACL_PAYLOAD_SIZE,
               "btstack_config.h: HCI_ACL_PAYLOAD_SIZE must hold TPP_BT_PORT_MAX_UNIT + "
               "3 (ATT) + 4 (L2CAP)");

tpp_btstack_state tpp_btstack_g;

void tpp_btstack_lock(void) {
    async_context_t *ctx = cyw43_arch_async_context();
    if (ctx != NULL) {
        async_context_acquire_lock_blocking(ctx);
    }
}

void tpp_btstack_unlock(void) {
    async_context_t *ctx = cyw43_arch_async_context();
    if (ctx != NULL) {
        async_context_release_lock(ctx);
    }
}

int32_t tpp_btstack_post(uint8_t kind, uint8_t gen, int32_t value, const uint8_t *bytes,
                         uint16_t len) {
    tpp_bt_sink *sink = tpp_btstack_g.sink;
    return sink != NULL ? tpp_bt_post(sink, kind, gen, value, bytes, len) : TPP_LINK_OK;
}

int32_t tpp_bt_port_register(tpp_bt_port *port, uint32_t encrypted) {
    if (port == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    tpp_btstack_state *s = &tpp_btstack_g;
    const uint8_t enc = encrypted != 0u ? 1u : 0u;
    if (s->phase != TPP_BTSTACK_PHASE_NONE) {
        return (s->owner == port && s->encrypted == enc) ? TPP_LINK_OK
                                                         : TPP_LINK_E_BAD_STATE;
    }
    s->owner = port;
    s->encrypted = enc;
    s->error = 0;
    s->phase = TPP_BTSTACK_PHASE_RECORDED; /* connect: the table is added by start, after
                                              the stack exists */
    uint16_t start = 0u, end = 0u;
    tpp_btstack_lock();
    int rc = 0;
    if (gatt_server_get_handle_range_for_service_with_uuid128(tpp_bt_uuid_service_be,
                                                              &start, &end)) {
        rc = tpp_btstack_attach(); /* use: the application's table has the service already
                                    */
    }
    tpp_btstack_unlock();
    if (rc != 0) {
        s->error = rc;
        s->phase = TPP_BTSTACK_PHASE_NONE;
        s->owner = NULL;
        return TPP_LINK_E_IO;
    }
    return TPP_LINK_OK;
}

int32_t tpp_bt_port_bind(tpp_bt_port *port, tpp_bt_sink *sink) {
    tpp_btstack_state *s = &tpp_btstack_g;
    if (port == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    tpp_btstack_lock(); /* callbacks run with the lock held: once it is ours, none posts
                           to the old sink */
    int32_t rc = TPP_LINK_OK;
    if (sink == NULL) {
        s->sink = NULL;
    } else if (s->owner != port || s->phase == TPP_BTSTACK_PHASE_NONE ||
               s->sink != NULL) {
        rc = TPP_LINK_E_BAD_STATE;
    } else {
        s->sink = sink;
        if (s->conn) { /* a central is connected already: say what it would have said */
            (void)tpp_btstack_post(TPP_BT_CONNECTED, s->gen, 0, NULL, 0u);
            (void)tpp_btstack_post(TPP_BT_MTU, s->gen, att_server_get_mtu(s->con), NULL,
                                   0u);
            if (s->sub) {
                (void)tpp_btstack_post(TPP_BT_SUBSCRIBED, s->gen, 1, NULL, 0u);
            }
        }
    }
    tpp_btstack_unlock();
    return rc;
}

int32_t tpp_bt_port_error(const tpp_bt_port *port) {
    return (port == NULL || port != tpp_btstack_g.owner) ? 0 : tpp_btstack_g.error;
}

int32_t tpp_bt_port_notify(tpp_bt_port *port, const uint8_t *unit, uint32_t len) {
    tpp_btstack_state *s = &tpp_btstack_g;
    if (port == NULL || unit == NULL || len == 0u || len > TPP_BT_PORT_MAX_UNIT) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    int32_t rc = TPP_LINK_E_BAD_STATE;
    tpp_btstack_lock();
    if (s->owner == port && s->conn && s->sub && !s->pending &&
        s->phase == TPP_BTSTACK_PHASE_ATTACHED) {
        const uint32_t max =
            s->sink != NULL ? tpp_bt_sink_max_unit(s->sink) : TPP_BT_PORT_MAX_UNIT;
        if (len > tpp_bt_unit(att_server_get_mtu(s->con), max)) {
            rc = TPP_LINK_E_INVALID_ARGUMENT;
        } else {
            memcpy(s->unit, unit, len); /* the unit is the caller's for the call only */
            s->unit_len = (uint16_t)len;
            s->pending = 1u;
            s->request.callback = tpp_btstack_on_can_send;
            s->request.context = NULL;
            const uint8_t status =
                att_server_request_to_send_notification(&s->request, s->con);
            if (status != 0u) { /* nothing follows */
                s->pending = 0u;
            }
            rc = tpp_btstack_requested(status);
        }
    }
    tpp_btstack_unlock();
    return rc;
}

int32_t tpp_bt_port_disconnect(tpp_bt_port *port) {
    tpp_btstack_state *s = &tpp_btstack_g;
    int32_t rc = TPP_LINK_E_BAD_STATE;
    tpp_btstack_lock();
    if (port != NULL && s->owner == port && s->conn) {
        rc = gap_disconnect(s->con) == 0u
                 ? TPP_LINK_OK
                 : TPP_LINK_E_IO; /* DISCONNECTED follows from the HCI event */
    }
    tpp_btstack_unlock();
    return rc;
}
