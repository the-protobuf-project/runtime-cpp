// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/tests/rig/rig.c The rig: see rig.h. @ingroup updates_tests */
#include "updates/tests/rig/rig.h"

#include <string.h>

#include "link.table.h"
#include "link/drivers/memory/connect.h"

/** The nonce source of one end: counts up from its seed. */
static uint32_t next_nonce(void *user) {
    rig_end *e = (rig_end *)user;
    return e->nonce++;
}

/** Sends one unit from this end: counted, and lost while the end is off or in a blackout
 * the test set. */
static int32_t end_send(void *user, const uint8_t *unit, uint32_t len) {
    rig_end *e = (rig_end *)user;
    e->sent++;
    if (!e->alive || *e->clock < e->blackout_until) {
        e->dropped++;
        return TPP_LINK_OK;
    }
    return e->bad_ops.send(e->bad_ops.user, unit, len);
}

/** Receives one unit at this end; a device that is off loses what it is sent. */
static int32_t end_receive(void *user, uint8_t *buf, uint32_t cap, uint32_t *len) {
    rig_end *e = (rig_end *)user;
    const int32_t rc = e->pair_ops.receive(e->pair_ops.user, buf, cap, len);
    if (rc == TPP_LINK_OK && !e->alive) {
        *len = 0u; /* a device that is off loses what it is sent */
    }
    return rc;
}

/** Wires one end of the rig over the lossy pair with the given seed; 0, or a negative
 * step that failed. */
static int end_wire(rig *r, rig_end *e, uint32_t index, uint64_t seed) {
    tpp_host_bad_config bc;
    memset(&bc, 0, sizeof bc);
    memset(e->slots, 0, sizeof e->slots);
    if (tpp_host_pair_ops(&r->pair, index, &e->pair_ops) != TPP_LINK_OK) {
        return -1;
    }
    bc.inner = e->pair_ops, bc.direction = TPP_HOST_BAD_SEND, bc.seed = seed,
    bc.delay_min_ms = 5u, bc.delay_max_ms = 40u, bc.reorder_hold_ms = 30u;
    bc.slots = e->slots, bc.slot_count = RIG_SLOTS, bc.data = e->slot_data,
    bc.data_len = (uint32_t)sizeof e->slot_data, bc.unit_max = r->unit;
    if (tpp_host_bad_init(&e->bad, &bc) != TPP_LINK_OK ||
        tpp_host_bad_ops(&e->bad, &e->bad_ops) != TPP_LINK_OK) {
        return -1;
    }
    e->clock = &r->now, e->alive = 1u;
    if (e->nonce == 0u) {
        e->nonce = index == 0u ? 0x1000u : 0x9000u;
    }
    return 0;
}

/** The config of both links of the rig: the table's sizes and the rig's window. */
static tpp_link_config link_config(const rig *r) {
    tpp_link_config c;
    memset(&c, 0, sizeof c);
    c.struct_size = (uint32_t)sizeof c, c.abi_version = TPP_LINK_ABI_VERSION;
    c.max_packet = r->unit, c.mtu = r->unit, c.channels = LINK_TABLE_CHANNELS_NEEDED,
    c.max_message = LINK_TABLE_MAX_MESSAGE;
    c.rx_slots = c.tx_slots = 4u, c.max_calls = 4u, c.stream_window = r->stream_window,
    c.transport_flags = TPP_LINK_T_BOUNDARIES;
    return c;
}

/* The link of one end on the wire of the rig: the config from the hub, the conn begun,
 * the ops of the end bound, the pump finished. */
static int end_link(rig *r, rig_end *e) {
    tpp_link_config c = link_config(r);
    tpp_link_transport_ops ops;
    uint32_t missing = 0u;
    if (tpp_link_hub_fill(&e->hub, &c) != TPP_LINK_OK ||
        tpp_link_conn_memory_size(&c) > sizeof e->mem) {
        return -1;
    }
    if (tpp_link_conn_begin(&e->conn, &c, r->unit, TPP_LINK_T_BOUNDARIES, next_nonce,
                            &missing, e->mem, (uint32_t)sizeof e->mem) != TPP_LINK_OK) {
        return -1;
    }
    memset(&ops, 0, sizeof ops);
    ops.struct_size = (uint32_t)sizeof ops, ops.abi_version = TPP_LINK_ABI_VERSION,
    ops.user = e, ops.send = end_send, ops.receive = end_receive, ops.mtu = r->unit,
    ops.flags = TPP_LINK_T_BOUNDARIES;
    tpp_link_conn_bind(&e->conn, &ops, NULL, 0);
    return tpp_link_conn_finish(&e->conn) == TPP_LINK_OK ? 0 : -1;
}

/** The io of the host for this rig: its step is rig_step. */
tpp_updates_host_io rig_io(rig *r) {
    tpp_updates_host_io io;
    memset(&io, 0, sizeof io);
    io.struct_size = (uint32_t)sizeof io, io.abi_version = TPP_UPDATES_ABI_VERSION,
    io.user = r, io.step = rig_step;
    return io;
}

/** Attaches the updates service to the device's hub and connects the device's end; 0, or
 * a negative step that failed. */
static int device_up(rig *r) {
    memset(&r->dev.hub, 0, sizeof r->dev.hub);
    memset(&r->dev.conn, 0, sizeof r->dev.conn);
    if (tpp_updates_attach(&r->dev.hub, r->svc_mem, (uint32_t)sizeof r->svc_mem, r->s.u,
                           r->stream_window, &r->svc) != TPP_UPDATES_OK) {
        return -2;
    }
    if (end_link(r, &r->dev) != 0) {
        return -3;
    }
    return tpp_updates_use(r->svc, tpp_link_conn_link(&r->dev.conn)) == TPP_UPDATES_OK
               ? 0
               : -4;
}

/** Attaches the host's updater to its hub and connects the host's end; 0, or a negative
 * step that failed. */
static int host_up(rig *r) {
    const tpp_updates_host_io io = rig_io(r);
    memset(&r->host.hub, 0, sizeof r->host.hub);
    memset(&r->host.conn, 0, sizeof r->host.conn);
    if (tpp_updates_host_attach(&r->host.hub, r->host_mem, (uint32_t)sizeof r->host_mem,
                                &r->hs) != TPP_UPDATES_OK) {
        return -5;
    }
    if (end_link(r, &r->host) != 0) {
        return -6;
    }
    return tpp_updates_host_use(r->hs, tpp_link_conn_link(&r->host.conn), &io) ==
                   TPP_UPDATES_OK
               ? 0
               : -7;
}

/** Builds the scenario, starts the core, the wire, both links and both services; 0, or a
 * negative number that names the step. */
int rig_open(rig *r, uint32_t profile, uint32_t erase_size, uint32_t image_size,
             uint32_t stream_window, uint32_t unit) {
    tpp_host_pair_config pc;
    int rc;
    memset(r, 0, sizeof *r);
    r->stream_window = stream_window, r->now = 1000u, r->unit = unit;
    if (scen_setup(&r->s, profile, erase_size, image_size) != 0) {
        return -1;
    }
    r->s.d.now_ms = r->now;
    if (scen_restart(&r->s, 0u, 1) != 0) {
        return -1;
    }
    memset(&pc, 0, sizeof pc);
    pc.mtu = r->unit, pc.flags = TPP_LINK_T_BOUNDARIES, pc.mem_ab = r->qab,
    pc.mem_ab_len = (uint32_t)sizeof r->qab, pc.mem_ba = r->qba,
    pc.mem_ba_len = (uint32_t)sizeof r->qba;
    if (tpp_host_pair_init(&r->pair, &pc) != TPP_LINK_OK) {
        return -1;
    }
    if (end_wire(r, &r->dev, 0u, 11u) != 0 || end_wire(r, &r->host, 1u, 22u) != 0) {
        return -1;
    }
    rc = device_up(r);
    if (rc == 0) {
        rc = host_up(r);
    }
    r->ok = rc == 0;
    return rc;
}

/** Frees the flash of the scenario. */
void rig_close(rig *r) {
    scen_free(&r->s);
}

/** Spoils what end (0 device, 1 host) sends with the rates and the seed; 0. */
int rig_spoil(rig *r, uint32_t end, const tpp_host_bad_rates *rates, uint64_t seed) {
    rig_end *e = end == 0u ? &r->dev : &r->host;
    e->bad.cfg.rates = *rates, e->bad.rng = seed | 1u;
    return 0;
}

/** Drops every unit that end (0 device, 1 host) sends for the next ms milliseconds. */
void rig_blackout(rig *r, uint32_t end, uint32_t ms) {
    (end == 0u ? &r->dev : &r->host)->blackout_until = r->now + ms;
}

/** Restarts the device for reason: a new core over the same flash, and its end brought up
 * again; 0, or negative. */
int rig_device_restart(rig *r, uint32_t reason) {
    uint64_t keep = r->dev.nonce;
    (void)keep;
    r->dev.alive = 0u;
    if (scen_restart(&r->s, reason, 0) != 0) {
        return -1;
    }
    r->dev.alive = 1u;
    return device_up(r);
}

/** Turns the device off for ms, after which it restarts for reason; 0. */
int rig_device_off(rig *r, uint32_t ms, uint32_t reason) {
    r->dev.alive = 0u, r->restart_at = r->now + ms, r->restart_reason = reason;
    return 0;
}

/** Takes the transport of both ends down and up again, with new nonces: the session is
 * lost, the cores keep their state. */
void rig_session_cut(rig *r) {
    tpp_link *a = tpp_link_conn_link(&r->dev.conn),
             *b = tpp_link_conn_link(&r->host.conn);
    (void)tpp_link_transport_down(a, r->now);
    (void)tpp_link_transport_down(b, r->now);
    (void)tpp_link_transport_up(a, next_nonce(&r->dev), r->now);
    (void)tpp_link_transport_up(b, next_nonce(&r->host), r->now);
}
