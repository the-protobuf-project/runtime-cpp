/** @file updates/tests/rig/rig.c The rig: see rig.h. @ingroup updates_tests */
#include "updates/tests/rig/rig.h"

#include <string.h>

#include "link.table.h"
#include "link/drivers/memory/connect.h"

static uint32_t next_nonce(void *user) {
    rig_end *e = (rig_end *)user;
    return e->nonce++;
}

static int32_t end_send(void *user, const uint8_t *unit, uint32_t len) {
    rig_end *e = (rig_end *)user;
    e->sent++;
    if (!e->alive || *e->clock < e->blackout_until) {
        e->dropped++;
        return TPP_LINK_OK;
    }
    return e->bad_ops.send(e->bad_ops.user, unit, len);
}

static int32_t end_receive(void *user, uint8_t *buf, uint32_t cap, uint32_t *len) {
    rig_end *e = (rig_end *)user;
    const int32_t rc = e->pair_ops.receive(e->pair_ops.user, buf, cap, len);
    if (rc == TPP_LINK_OK && !e->alive) *len = 0u; /* a device that is off loses what it is sent */
    return rc;
}

static int end_wire(rig *r, rig_end *e, uint32_t index, uint64_t seed) {
    tpp_host_bad_config bc;
    memset(&bc, 0, sizeof bc);
    memset(e->slots, 0, sizeof e->slots);
    if (tpp_host_pair_ops(&r->pair, index, &e->pair_ops) != TPP_LINK_OK) return -1;
    bc.inner = e->pair_ops, bc.direction = TPP_HOST_BAD_SEND, bc.seed = seed, bc.delay_min_ms = 5u, bc.delay_max_ms = 40u, bc.reorder_hold_ms = 30u;
    bc.slots = e->slots, bc.slot_count = RIG_SLOTS, bc.data = e->slot_data, bc.data_len = (uint32_t)sizeof e->slot_data, bc.unit_max = r->unit;
    if (tpp_host_bad_init(&e->bad, &bc) != TPP_LINK_OK || tpp_host_bad_ops(&e->bad, &e->bad_ops) != TPP_LINK_OK) return -1;
    e->clock = &r->now, e->alive = 1u;
    if (e->nonce == 0u) e->nonce = index == 0u ? 0x1000u : 0x9000u;
    return 0;
}

static tpp_link_config link_config(const rig *r) {
    tpp_link_config c;
    memset(&c, 0, sizeof c);
    c.struct_size = (uint32_t)sizeof c, c.abi_version = TPP_LINK_ABI_VERSION;
    c.max_packet = r->unit, c.mtu = r->unit, c.channels = LINK_TABLE_CHANNELS_NEEDED, c.max_message = LINK_TABLE_MAX_MESSAGE;
    c.rx_slots = c.tx_slots = 4u, c.max_calls = 4u, c.stream_window = r->stream_window, c.transport_flags = TPP_LINK_T_BOUNDARIES;
    return c;
}

/* The link of one end on the wire of the rig: the config from the hub, the conn begun, the ops of the end bound, the pump finished. */
static int end_link(rig *r, rig_end *e) {
    tpp_link_config c = link_config(r);
    tpp_link_transport_ops ops;
    uint32_t missing = 0u;
    if (tpp_link_hub_fill(&e->hub, &c) != TPP_LINK_OK || tpp_link_conn_memory_size(&c) > sizeof e->mem) return -1;
    if (tpp_link_conn_begin(&e->conn, &c, r->unit, TPP_LINK_T_BOUNDARIES, next_nonce, &missing, e->mem, (uint32_t)sizeof e->mem) != TPP_LINK_OK) return -1;
    memset(&ops, 0, sizeof ops);
    ops.struct_size = (uint32_t)sizeof ops, ops.abi_version = TPP_LINK_ABI_VERSION, ops.user = e, ops.send = end_send, ops.receive = end_receive, ops.mtu = r->unit,
    ops.flags = TPP_LINK_T_BOUNDARIES;
    tpp_link_conn_bind(&e->conn, &ops, NULL, 0);
    return tpp_link_conn_finish(&e->conn) == TPP_LINK_OK ? 0 : -1;
}

tpp_updates_host_io rig_io(rig *r) {
    tpp_updates_host_io io;
    memset(&io, 0, sizeof io);
    io.struct_size = (uint32_t)sizeof io, io.abi_version = TPP_UPDATES_ABI_VERSION, io.user = r, io.step = rig_step;
    return io;
}

static int device_up(rig *r) {
    memset(&r->dev.hub, 0, sizeof r->dev.hub);
    memset(&r->dev.conn, 0, sizeof r->dev.conn);
    if (tpp_updates_attach(&r->dev.hub, r->svc_mem, (uint32_t)sizeof r->svc_mem, r->s.u, r->stream_window, &r->svc) != TPP_UPDATES_OK) return -2;
    if (end_link(r, &r->dev) != 0) return -3;
    return tpp_updates_use(r->svc, tpp_link_conn_link(&r->dev.conn)) == TPP_UPDATES_OK ? 0 : -4;
}

static int host_up(rig *r) {
    const tpp_updates_host_io io = rig_io(r);
    memset(&r->host.hub, 0, sizeof r->host.hub);
    memset(&r->host.conn, 0, sizeof r->host.conn);
    if (tpp_updates_host_attach(&r->host.hub, r->host_mem, (uint32_t)sizeof r->host_mem, &r->hs) != TPP_UPDATES_OK) return -5;
    if (end_link(r, &r->host) != 0) return -6;
    return tpp_updates_host_use(r->hs, tpp_link_conn_link(&r->host.conn), &io) == TPP_UPDATES_OK ? 0 : -7;
}

int rig_open(rig *r, uint32_t profile, uint32_t erase_size, uint32_t image_size, uint32_t stream_window, uint32_t unit) {
    tpp_host_pair_config pc;
    int rc;
    memset(r, 0, sizeof *r);
    r->stream_window = stream_window, r->now = 1000u, r->unit = unit;
    if (scen_setup(&r->s, profile, erase_size, image_size) != 0) return -1;
    r->s.d.now_ms = r->now;
    if (scen_restart(&r->s, 0u, 1) != 0) return -1;
    memset(&pc, 0, sizeof pc);
    pc.mtu = r->unit, pc.flags = TPP_LINK_T_BOUNDARIES, pc.mem_ab = r->qab, pc.mem_ab_len = (uint32_t)sizeof r->qab, pc.mem_ba = r->qba, pc.mem_ba_len = (uint32_t)sizeof r->qba;
    if (tpp_host_pair_init(&r->pair, &pc) != TPP_LINK_OK) return -1;
    if (end_wire(r, &r->dev, 0u, 11u) != 0 || end_wire(r, &r->host, 1u, 22u) != 0) return -1;
    rc = device_up(r);
    if (rc == 0) rc = host_up(r);
    r->ok = rc == 0;
    return rc;
}

void rig_close(rig *r) {
    scen_free(&r->s);
}

int rig_spoil(rig *r, uint32_t end, const tpp_host_bad_rates *rates, uint64_t seed) {
    rig_end *e = end == 0u ? &r->dev : &r->host;
    e->bad.cfg.rates = *rates, e->bad.rng = seed | 1u;
    return 0;
}

void rig_blackout(rig *r, uint32_t end, uint32_t ms) { (end == 0u ? &r->dev : &r->host)->blackout_until = r->now + ms; }

int rig_device_restart(rig *r, uint32_t reason) {
    uint64_t keep = r->dev.nonce;
    (void)keep;
    r->dev.alive = 0u;
    if (scen_restart(&r->s, reason, 0) != 0) return -1;
    r->dev.alive = 1u;
    return device_up(r);
}

int rig_device_off(rig *r, uint32_t ms, uint32_t reason) {
    r->dev.alive = 0u, r->restart_at = r->now + ms, r->restart_reason = reason;
    return 0;
}

void rig_session_cut(rig *r) {
    tpp_link *a = tpp_link_conn_link(&r->dev.conn), *b = tpp_link_conn_link(&r->host.conn);
    (void)tpp_link_transport_down(a, r->now);
    (void)tpp_link_transport_down(b, r->now);
    (void)tpp_link_transport_up(a, next_nonce(&r->dev), r->now);
    (void)tpp_link_transport_up(b, next_nonce(&r->host), r->now);
}

/* One round of an end: the link, the services' polls until nothing moves, the link again. next is when it wants to be called. */
static void turn(rig_end *e, uint64_t now, uint64_t *next) {
    uint64_t n = UINT64_MAX;
    (void)tpp_host_bad_advance(&e->bad, now);
    do {
        (void)tpp_link_conn_step(&e->conn, now, &n);
    } while (tpp_link_hub_poll(&e->hub, now) != 0);
    *next = n;
}

int32_t rig_step(void *user, uint64_t *now_ms) {
    rig *r = (rig *)user;
    uint64_t next_d = UINT64_MAX, next_h = UINT64_MAX, wake = UINT64_MAX, next, dt = 1u;
    if (r->restart_at != 0u && r->now >= r->restart_at) {
        r->restart_at = 0u;
        if (rig_device_restart(r, r->restart_reason) != 0) return TPP_UPDATES_E_BAD_STATE;
    }
    if (r->s.d.cut.dead && r->dev.alive) { /* the core asked for a restart: the device is off for 300 ms */
        r->s.d.cut.dead = 0u;
        (void)rig_device_off(r, 300u, TPP_UPDATES_RESET_SOFTWARE);
    }
    r->s.d.now_ms = r->now;
    if (r->fault_call != 0u && r->hs != NULL && tpp_updates_host_notes_get(r->hs).calls >= r->fault_call) { /* the call has been made: its units are lost from now on */
        rig_blackout(r, r->fault_end, r->fault_ms);
        r->fault_call = 0u;
    }
    if (r->cut_after != 0u && (r->cut_end == 0u ? r->dev.sent : r->host.sent) >= r->cut_after) {
        rig_session_cut(r);
        r->cut_after = 0u;
    }
    if (r->dev.alive) {
        turn(&r->dev, r->now, &next_d);
        if (r->core_period == 0u || r->now >= r->next_core) { /* a slow flash: the core runs every core_period ms */
            (void)tpp_updates_service_turn(r->svc, r->now, &wake);
            r->next_core = r->now + r->core_period;
        } else wake = r->next_core;
        (void)tpp_link_conn_step(&r->dev.conn, r->now, &next_d);
    }
    turn(&r->host, r->now, &next_h);
    (void)tpp_host_bad_advance(&r->dev.bad, r->now);
    next = next_d < next_h ? next_d : next_h;
    if (wake != 0u && wake < next) next = wake;
    if (r->restart_at != 0u && r->restart_at < next) next = r->restart_at;
    if (next != UINT64_MAX && next > r->now + 1u) dt = next - r->now < 25u ? next - r->now : 25u;
    r->now += dt;
    *now_ms = r->now;
    return TPP_UPDATES_OK;
}

int rig_wait_open(rig *r, uint32_t ms) {
    const uint64_t end = r->now + ms;
    uint64_t now = r->now;
    while (r->now < end) {
        if (tpp_link_get_state(tpp_link_conn_link(&r->host.conn)) == TPP_LINK_STATE_OPEN && r->dev.alive && tpp_link_get_state(tpp_link_conn_link(&r->dev.conn)) == TPP_LINK_STATE_OPEN) return 1;
        (void)rig_step(r, &now);
    }
    return 0;
}
