// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/bluetooth/nimble/start.c Connect: the port starts, owns
 * and stops NimBLE (tpp_bt_port_start, tpp_bt_port_stop). Application task; they may
 * block for the milliseconds that the host takes. @ingroup link_stacks */
#include <string.h>

#include "link/platforms/os/os.h"
#include "link/platforms/stacks/bluetooth/nimble/state.h"

/** How long start waits for the host to synchronise with the controller, in milliseconds.
 */
#ifndef TPP_NIMBLE_SYNC_MS
#define TPP_NIMBLE_SYNC_MS 10000u
#endif

/* The sync callback gets no argument: the singleton says whose it is. Host task. */
void tpp_nimble_on_sync(void) {
    tpp_nimble_state *s = tpp_nimble_current();
    if (s != NULL && tpp_nimble_has(s, TPP_NIMBLE_F_RUN)) {
        int rc = ble_hs_util_ensure_addr(0);
        if (rc == 0) {
            rc = tpp_nimble_advertise(s);
        }
        s->error = rc;
        tpp_nimble_flags(s, TPP_NIMBLE_F_SYNC, 0u);
    }
}

/** The task that runs NimBLE's host until nimble_port_stop. @param param unused */
static void host_task(void *param) {
    (void)param;
    nimble_port_run(); /* returns when nimble_port_stop is called */
    nimble_port_freertos_deinit();
}

void tpp_nimble_teardown(tpp_nimble_state *s) {
    tpp_nimble_flags(s, 0u, TPP_NIMBLE_F_RUN); /* no advertising again from here on */
    if (tpp_nimble_has(s, TPP_NIMBLE_F_TASK)) {
        (void)ble_gap_adv_stop();
        (void)nimble_port_stop(); /* ends the connection (DISCONNECTED is posted) and the
                                     host task */
    }
    tpp_nimble_unlisten(s);
    if (tpp_nimble_has(s, TPP_NIMBLE_F_INIT)) {
        ble_hs_cfg.sync_cb = NULL;
        (void)nimble_port_deinit();
    }
    const int32_t error = s->error;
    tpp_bt_sink *sink = s->sink;
    memset(s, 0, sizeof *s);
    s->error = error;
    s->sink = sink; /* unbind (tpp_bt_port_bind with NULL) comes next and clears it */
    (void)tpp_nimble_adopt(NULL);
}

/** Sets up the host, the service, the listener and the preferred MTU; before the host
 * task exists. The stack's code, 0 for success. @param s the state of the port
 * @return 0, or the stack's code */
static int prepare(tpp_nimble_state *s) {
    ble_svc_gap_init();
    ble_svc_gatt_init();
    int rc = tpp_nimble_add_services(tpp_nimble_has(s, TPP_NIMBLE_F_ENC) != 0 ? 1u : 0u);
    if (rc == 0) {
        s->phase = TPP_NIMBLE_PHASE_ADDED;
        rc = tpp_nimble_listen(s);
    }
    if (rc == 0) {
        const uint32_t unit =
            s->sink != NULL ? tpp_bt_sink_max_unit(s->sink) : TPP_BT_PORT_MAX_UNIT;
        rc = ble_att_set_preferred_mtu(tpp_bt_preferred_mtu(unit));
    }
    if (rc == 0) {
        char name[TPP_BT_NAME_MAX + 1u]; /* the name that a central reads from the GAP
                                            service (the scan response carries it too) */
        memcpy(name, s->name, s->name_len);
        name[s->name_len] = '\0';
        rc = ble_svc_gap_device_name_set(name);
    }
    return rc;
}

/** Tears the port down after a failed start, keeps NimBLE's error code in s->error, and
 * returns Io. @param s the state of the port @param rc NimBLE's error code
 * @return TPP_LINK_E_IO */
static int32_t fail(tpp_nimble_state *s, int rc) {
    const int32_t error = rc;
    tpp_nimble_teardown(s);
    s->error = error;
    return TPP_LINK_E_IO;
}

int32_t tpp_bt_port_start(tpp_bt_port *port, const char *name) {
    if (port == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    tpp_nimble_state *s = (tpp_nimble_state *)(void *)port->bytes;
    uint32_t len = 0u;
    while (name != NULL && len <= TPP_BT_NAME_MAX && name[len] != '\0') {
        len++;
    }
    if (len == 0u || len > TPP_BT_NAME_MAX) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (s != tpp_nimble_current() || s->phase != TPP_NIMBLE_PHASE_RECORDED ||
        tpp_nimble_has(s, TPP_NIMBLE_F_RUN)) {
        return TPP_LINK_E_BAD_STATE;
    }
    memcpy(s->name, name, len);
    s->name_len = (uint8_t)len;
    s->error = 0;
    const int init = nimble_port_init();
    if (init != 0) {
        return fail(s, init);
    }
    tpp_nimble_flags(s, TPP_NIMBLE_F_INIT | TPP_NIMBLE_F_RUN, 0u);
    const int rc = prepare(s);
    if (rc != 0) {
        return fail(s, rc);
    }
    ble_hs_cfg.sync_cb = tpp_nimble_on_sync;
    nimble_port_freertos_init(host_task);
    tpp_nimble_flags(s, TPP_NIMBLE_F_TASK, 0u);
    const uint64_t until = tpp_os_now_ms() + TPP_NIMBLE_SYNC_MS;
    while (!tpp_nimble_has(s, TPP_NIMBLE_F_SYNC) && tpp_os_now_ms() < until) {
        vTaskDelay(1);
    }
    if (!tpp_nimble_has(s, TPP_NIMBLE_F_SYNC)) {
        return fail(s, BLE_HS_ETIMEOUT);
    }
    return s->error != 0 ? fail(s, s->error) : TPP_LINK_OK;
}

void tpp_bt_port_stop(tpp_bt_port *port) {
    tpp_nimble_state *s = port == NULL ? NULL : (tpp_nimble_state *)(void *)port->bytes;
    if (s != NULL && s == tpp_nimble_current()) { /* also a port that never started: it
                                                     gives the singleton back */
        tpp_nimble_teardown(s);
    }
}
