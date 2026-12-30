// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/tests/rig/rig_step.c The clock of the rig: rig_step runs both ends and
 * the core once and moves the time, rig_wait_open waits for both links to open (see
 * rig.h). @ingroup updates_tests */
#include "updates/tests/rig/rig.h"

#include <stddef.h>
#include <stdint.h>

#include "link/drivers/memory/connect.h"

/* One round of an end: the link, the services' polls until nothing moves, the link again.
 * next is when it wants to be called. */
static void turn(rig_end *e, uint64_t now, uint64_t *next) {
    uint64_t n = UINT64_MAX;
    (void)tpp_host_bad_advance(&e->bad, now);
    do {
        (void)tpp_link_conn_step(&e->conn, now, &n);
    } while (tpp_link_hub_poll(&e->hub, now) != 0);
    *next = n;
}

/** One round of both ends and of the clock, with the restart of a device that is off when
 * its time comes; 0, or a negative status. */
int32_t rig_step(void *user, uint64_t *now_ms) {
    rig *r = (rig *)user;
    uint64_t next_d = UINT64_MAX, next_h = UINT64_MAX, wake = UINT64_MAX, next, dt = 1u;
    if (r->restart_at != 0u && r->now >= r->restart_at) {
        r->restart_at = 0u;
        if (rig_device_restart(r, r->restart_reason) != 0) {
            return TPP_UPDATES_E_BAD_STATE;
        }
    }
    if (r->s.d.cut.dead &&
        r->dev.alive) { /* the core asked for a restart: the device is off for 300 ms */
        r->s.d.cut.dead = 0u;
        (void)rig_device_off(r, 300u, TPP_UPDATES_RESET_SOFTWARE);
    }
    r->s.d.now_ms = r->now;
    if (r->fault_call != 0u && r->hs != NULL &&
        tpp_updates_host_notes_get(r->hs).calls >=
            r->fault_call) { /* the call has been made: its units are lost from now on */
        rig_blackout(r, r->fault_end, r->fault_ms);
        r->fault_call = 0u;
    }
    if (r->cut_after != 0u &&
        (r->cut_end == 0u ? r->dev.sent : r->host.sent) >= r->cut_after) {
        rig_session_cut(r);
        r->cut_after = 0u;
    }
    if (r->dev.alive) {
        turn(&r->dev, r->now, &next_d);
        if (r->core_period == 0u ||
            r->now >=
                r->next_core) { /* a slow flash: the core runs every core_period ms */
            (void)tpp_updates_service_turn(r->svc, r->now, &wake);
            r->next_core = r->now + r->core_period;
        } else {
            wake = r->next_core;
        }
        (void)tpp_link_conn_step(&r->dev.conn, r->now, &next_d);
    }
    turn(&r->host, r->now, &next_h);
    (void)tpp_host_bad_advance(&r->dev.bad, r->now);
    next = next_d < next_h ? next_d : next_h;
    if (wake != 0u && wake < next) {
        next = wake;
    }
    if (r->restart_at != 0u && r->restart_at < next) {
        next = r->restart_at;
    }
    if (next != UINT64_MAX && next > r->now + 1u) {
        dt = next - r->now < 25u ? next - r->now : 25u;
    }
    r->now += dt;
    *now_ms = r->now;
    return TPP_UPDATES_OK;
}

/** Steps until the links of both ends are open; 1, or 0 after ms. */
int rig_wait_open(rig *r, uint32_t ms) {
    const uint64_t end = r->now + ms;
    uint64_t now = r->now;
    while (r->now < end) {
        if (tpp_link_get_state(tpp_link_conn_link(&r->host.conn)) ==
                TPP_LINK_STATE_OPEN &&
            r->dev.alive &&
            tpp_link_get_state(tpp_link_conn_link(&r->dev.conn)) == TPP_LINK_STATE_OPEN) {
            return 1;
        }
        (void)rig_step(r, &now);
    }
    return 0;
}
