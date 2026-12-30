// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/onelink/rig.c The rig: see rig.h. @ingroup updates_onelink */
#include "rig.h"

#include <string.h>

#include "link.table.h"
#include "link/drivers/memory/connect.h"

/** The config of both links of the rig: the unit size of the rig, the table's channels
 * and message size, four slots and calls, a stream window of 2. @param r the rig (its
 * channels) @return the config */
static tpp_link_config link_config(const ol_rig *r) {
    tpp_link_config c = {
        TPP_LINK_HEAD(tpp_link_config),
        .max_packet = OL_UNIT,
        .mtu = OL_UNIT,
        .channels = r->channels != 0u ? r->channels : LINK_TABLE_CHANNELS_NEEDED,
        .max_message = LINK_TABLE_MAX_MESSAGE,
        .rx_slots = 4u,
        .tx_slots = 4u,
        .max_calls = 4u,
        .stream_window = 2u};
    return c;
}

/** The device: the updates glue first (it takes the credit), then the Thermometer, on the
 * hub; then the link on end 0 of the wire (borrowed, so that a restart can use it again).
 * @param r the rig @return 0, or a negative step number that failed */
static int device_up(ol_rig *r) {
    tpp_link_config c = link_config(r);
    if (tpp_updates_attach(&r->dev_hub, r->svc_mem, (uint32_t)sizeof r->svc_mem, r->s.u,
                           2u, &r->svc) != TPP_UPDATES_OK) {
        return -2;
    }
    if (thermo_attach(&r->dev_hub, r->thermo_mem, (uint32_t)sizeof r->thermo_mem,
                      r->gate.core != NULL ? thermo_gate_update : NULL, &r->gate,
                      &r->th) != TPP_LINK_OK) {
        return -3;
    }
    if (tpp_link_hub_fill(&r->dev_hub, &c) != TPP_LINK_OK ||
        tpp_link_memory_use(&r->dev_conn, &r->pair, 0u, NULL, &c, r->dev_mem,
                            (uint32_t)sizeof r->dev_mem) != TPP_LINK_OK) {
        return -4;
    }
    if (tpp_updates_use(r->svc, tpp_link_conn_link(&r->dev_conn)) != TPP_UPDATES_OK) {
        return -5;
    }
    return thermo_use(r->th, tpp_link_conn_link(&r->dev_conn)) == TPP_LINK_OK ? 0 : -6;
}

/** Attaches the host's services to its hub and connects the host's end of the pair.
 * @param r the rig @param hook the hook of the replay items, or NULL @return 0, or a
 * negative step number that failed */
static int host_up(ol_rig *r, thermo_item_hook hook) {
    tpp_link_config c = link_config(r);
    const tpp_updates_host_io io = ol_io(r);
    if (tpp_updates_host_attach(&r->host_hub, r->host_svc_mem,
                                (uint32_t)sizeof r->host_svc_mem,
                                &r->hs) != TPP_UPDATES_OK) {
        return -7;
    }
    if (thermo_host_attach(&r->host_hub, r->thermo_host_mem,
                           (uint32_t)sizeof r->thermo_host_mem, &r->thh) != TPP_LINK_OK) {
        return -8;
    }
    if (tpp_link_hub_fill(&r->host_hub, &c) != TPP_LINK_OK ||
        tpp_link_memory_connect(&r->host_conn, &r->pair, 1u, NULL, &c, r->host_mem,
                                (uint32_t)sizeof r->host_mem) != TPP_LINK_OK) {
        return -9;
    }
    if (thermo_host_use(r->thh, tpp_link_conn_link(&r->host_conn), hook, r) !=
        TPP_LINK_OK) {
        return -10;
    }
    return tpp_updates_host_use(r->hs, tpp_link_conn_link(&r->host_conn), &io) ==
                   TPP_UPDATES_OK
               ? 0
               : -11;
}

int ol_open(ol_rig *r, uint32_t image_size, int hold_replay, thermo_item_hook hook) {
    tpp_host_pair_config pc;
    int rc;
    const uint32_t channels = r->channels;
    memset(r, 0, sizeof *r);
    r->channels = channels, r->now = 1000u;
    if (scen_setup(&r->s, 1u, 4096u, image_size) != 0) {
        return -1;
    }
    r->s.d.now_ms = r->now;
    if (scen_restart(&r->s, 0u, 1) != 0) {
        return -1;
    }
    memset(&pc, 0, sizeof pc);
    pc.mtu = OL_UNIT, pc.flags = TPP_LINK_T_BOUNDARIES, pc.mem_ab = r->qab,
    pc.mem_ab_len = (uint32_t)sizeof r->qab, pc.mem_ba = r->qba,
    pc.mem_ba_len = (uint32_t)sizeof r->qba;
    if (tpp_host_pair_init(&r->pair, &pc) != TPP_LINK_OK) {
        return -1;
    }
    r->hold = (uint32_t)hold_replay, r->gate.core = hold_replay ? r->s.u : NULL;
    rc = device_up(r);
    return rc != 0 ? rc : host_up(r, hook);
}

void ol_close(ol_rig *r) {
    tpp_link_conn_close(&r->dev_conn);
    tpp_link_conn_close(&r->host_conn);
    scen_free(&r->s);
}

tpp_updates_host_io ol_io(ol_rig *r) {
    tpp_updates_host_io io;
    memset(&io, 0, sizeof io);
    io.struct_size = (uint32_t)sizeof io, io.abi_version = TPP_UPDATES_ABI_VERSION,
    io.user = r, io.step = ol_step;
    return io;
}

/** The core asked for a restart (the switch): the device is off for 300 ms and loses what
 * it is sent, then a new core over the same flash, a new hub and a new link on the same
 * wire. @param r the rig @return 0, or a negative step number that failed */
static int restart(ol_rig *r) {
    tpp_link_conn_close(&r->dev_conn);
    memset(&r->dev_hub, 0, sizeof r->dev_hub);
    memset(&r->dev_conn, 0, sizeof r->dev_conn);
    r->off = 0u;
    if (scen_restart(&r->s, TPP_UPDATES_RESET_SOFTWARE, 0) != 0) {
        return -1;
    }
    r->gate.core = r->hold ? r->s.u : NULL;
    return device_up(r);
}

/** Drops every unit that waits for the device: a lost link, for the tests that need one.
 * @param r the rig */
static void lose_what_the_device_is_sent(ol_rig *r) {
    tpp_link_transport_ops ops;
    uint8_t unit[OL_UNIT];
    uint32_t len = 0u;
    if (tpp_host_pair_ops(&r->pair, 0u, &ops) != TPP_LINK_OK) {
        return;
    }
    while (ops.receive(ops.user, unit, (uint32_t)sizeof unit, &len) == TPP_LINK_OK &&
           len != 0u) {
        len = 0u;
    }
}

/** One round of an end: the link, the services' polls until nothing moves, the link
 * again. @param conn the link @param hub its hub @param now the clock */
static void turn(tpp_link_conn *conn, tpp_link_hub *hub, uint64_t now) {
    uint64_t next = 0u;
    do {
        (void)tpp_link_conn_step(conn, now, &next);
    } while (tpp_link_hub_poll(hub, now) != 0);
}

int32_t ol_step(void *user, uint64_t *now_ms) {
    ol_rig *r = (ol_rig *)user;
    uint64_t wake = 0u;
    if (!r->off && r->s.d.cut.dead) {
        r->s.d.cut.dead = 0u, r->off = 1u, r->back_at = r->now + 300u;
    }
    if (r->off && r->now >= r->back_at && restart(r) != 0) {
        return TPP_UPDATES_E_BAD_STATE;
    }
    r->s.d.now_ms = r->now;
    if (r->off) {
        lose_what_the_device_is_sent(r);
    } else {
        turn(&r->dev_conn, &r->dev_hub, r->now);
        (void)tpp_updates_service_turn(r->svc, r->now, &wake);
        thermo_turn(r->th, r->now);
        turn(&r->dev_conn, &r->dev_hub, r->now);
    }
    turn(&r->host_conn, &r->host_hub, r->now);
    r->now += 1u;
    *now_ms = r->now;
    return TPP_UPDATES_OK;
}

int ol_wait_open(ol_rig *r, uint32_t ms) {
    const uint64_t end = r->now + ms;
    uint64_t now = r->now;
    while (r->now < end) {
        if (tpp_link_get_state(tpp_link_conn_link(&r->host_conn)) ==
                TPP_LINK_STATE_OPEN &&
            tpp_link_get_state(tpp_link_conn_link(&r->dev_conn)) == TPP_LINK_STATE_OPEN) {
            return 1;
        }
        (void)ol_step(r, &now);
    }
    return 0;
}
