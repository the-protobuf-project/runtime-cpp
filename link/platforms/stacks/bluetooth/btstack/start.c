// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/bluetooth/btstack/start.c Optional: BTstack's own licence
   forbids commercial use without an agreement with its authors and the Pico SDK's licence
   for the radio allows it on Pico W family boards only; nothing of either is copied here.
   Connect: the port starts, owns and stops BTstack (tpp_bt_port_start, tpp_bt_port_stop).
   Application task; they may block for the seconds that the controller takes. See port.c.
   @ingroup link_stacks */
#include <string.h>

#include "FreeRTOS.h"
#include "task.h"

#include "ble/sm.h"
#include "gap.h"
#include "l2cap.h"
#include "link/platforms/os/os.h"
#include "link/platforms/stacks/bluetooth/btstack/state.h"
#include "pico/async_context.h"
#include "pico/cyw43_arch.h"

#define ADV_INTERVAL 0x0030u  ///< the advertising interval: 30 ms in units of 0.625 ms
#define ADV_IND 0u  ///< the advertising type: connectable and scannable undirected
#define ADV_CHANNELS 0x07u  ///< the advertising channels: 37, 38 and 39
#define STOP_MS 3000u  ///< how long stop waits for the connection to end, in milliseconds

/** True while BTstack's run loop is running (read across threads). @return non-zero while
 * the controller is working */
static int running(void) {
    return __atomic_load_n(&tpp_btstack_g.working, __ATOMIC_ACQUIRE) != 0u;
}

/** Sets up the stack's objects and the advertising, with the lock held. @param s the
 * state of the port @return 0, or the error of tpp_btstack_attach */
static int bring_up(tpp_btstack_state *s) {
    static bd_addr_t no_peer; /* the address of a directed advertisement: unused, zero */
    l2cap_init();
    sm_init();
    sm_set_io_capabilities(IO_CAPABILITY_NO_INPUT_NO_OUTPUT); /* Just Works */
    sm_set_authentication_requirements(SM_AUTHREQ_BONDING);
    att_server_init(s->encrypted ? tpp_btstack_db_encrypted() : tpp_btstack_db_plain(),
                    NULL, NULL);
    const int rc = tpp_btstack_attach();
    if (rc != 0) {
        return rc;
    }
    const uint32_t unit =
        s->sink != NULL ? tpp_bt_sink_max_unit(s->sink) : TPP_BT_PORT_MAX_UNIT;
    l2cap_set_max_le_mtu(tpp_bt_preferred_mtu(
        unit)); /* BTstack only lowers it: the ceiling is HCI_ACL_PAYLOAD_SIZE - 4 */
    s->adv_len = (uint8_t)tpp_bt_adv_data(s->adv);
    s->scan_len = (uint8_t)tpp_bt_scan_response(s->name, s->name_len, s->scan);
    gap_advertisements_set_params(ADV_INTERVAL, ADV_INTERVAL, ADV_IND, 0u, no_peer,
                                  ADV_CHANNELS, 0u);
    gap_advertisements_set_data(s->adv_len, s->adv);
    gap_scan_response_set_data(s->scan_len, s->scan);
    gap_advertisements_enable(1);
    (void)hci_power_control(HCI_POWER_ON);
    return 0;
}

/** Stops the port after a failed start, keeps BTstack's error code in s->error, and
 * returns Io. @param s the state of the port @param rc BTstack's error code
 * @return TPP_LINK_E_IO */
static int32_t fail(tpp_btstack_state *s, int rc) {
    const int32_t error = rc;
    tpp_bt_port_stop((tpp_bt_port *)s->owner);
    s->error = error;
    return TPP_LINK_E_IO;
}

int32_t tpp_bt_port_start(tpp_bt_port *port, const char *name) {
    tpp_btstack_state *s = &tpp_btstack_g;
    if (port == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    uint32_t len = 0u;
    while (name != NULL && len <= TPP_BT_NAME_MAX && name[len] != '\0') {
        len++;
    }
    if (len == 0u || len > TPP_BT_NAME_MAX) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (s->owner != port || s->phase != TPP_BTSTACK_PHASE_RECORDED || s->run) {
        return TPP_LINK_E_BAD_STATE;
    }
    memcpy(s->name, name, len);
    s->name_len = (uint8_t)len;
    s->error = 0;
    s->run = 1u;
    if (cyw43_arch_async_context() ==
        NULL) { /* the application did not start the radio: we do (it starts BTstack too,
                   with pico_btstack_cyw43) */
        const int init = cyw43_arch_init();
        if (init != 0) {
            return fail(s, init);
        }
        s->arch = 1u;
    }
    tpp_btstack_lock();
    const int rc = bring_up(s);
    tpp_btstack_unlock();
    if (rc != 0) {
        return fail(s, rc);
    }
    const uint64_t until = tpp_os_now_ms() + TPP_BTSTACK_START_MS;
    while (!running() && tpp_os_now_ms() < until) {
        vTaskDelay(1);
    }
    return running() ? TPP_LINK_OK : fail(s, TPP_BTSTACK_E_TIMEOUT);
}

void tpp_bt_port_stop(tpp_bt_port *port) {
    tpp_btstack_state *s = &tpp_btstack_g;
    if (port == NULL || s->owner != port ||
        !s->run) { /* also a port that never started */
        return;
    }
    tpp_btstack_lock();
    gap_advertisements_enable(0);
    if (s->conn) {
        (void)gap_disconnect(s->con);
    }
    tpp_btstack_unlock();
    const uint64_t until = tpp_os_now_ms() + STOP_MS;
    while (__atomic_load_n(&s->conn, __ATOMIC_ACQUIRE) != 0u && tpp_os_now_ms() < until) {
        vTaskDelay(1);
    }
    tpp_btstack_lock();
    (void)hci_power_control(HCI_POWER_OFF);
    hci_remove_event_handler(&s->hci);
    tpp_btstack_unlock();
    if (s->arch) {
        cyw43_arch_deinit();
    }
    s->run = 0u;
    s->arch = 0u;
    s->conn = 0u;
    s->sub = 0u;
    s->pending = 0u;
    s->name_handle = 0u;
    __atomic_store_n(&s->working, 0u, __ATOMIC_RELEASE);
    s->phase = TPP_BTSTACK_PHASE_RECORDED;
}
