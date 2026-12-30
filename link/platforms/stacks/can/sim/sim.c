// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/platforms/stacks/can/sim/sim.c
 * The bus of the simulated CAN: arbitration, the ACK slot, error counts, delivery with the faults a test asks for. See sim.h.
 * @ingroup link_stacks */
#include <string.h>

#include "link/platforms/stacks/can/sim/sim_node.h"
#include "tpp/link/codes.h"

#define BIG UINT64_MAX  ///< no time, no key: larger than any

void tpp_can_sim_init(tpp_can_sim *bus, uint32_t bit_rate) {
    memset(bus, 0, sizeof *bus);
    bus->bit_rate = bit_rate != 0u ? bit_rate : 500000u;
    bus->rng = 88172645463325252ull;
}

int32_t tpp_can_sim_attach(tpp_can_sim *bus, uint32_t node, tpp_can *port) {
    if (bus == NULL || port == NULL || node >= TPP_CAN_SIM_NODES) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (bus->node[node].attached) {
        return TPP_LINK_E_BAD_STATE;
    }
    memset(&bus->node[node], 0, sizeof bus->node[node]);
    bus->node[node].attached = 1;
    bus->node[node].state = TPP_CAN_ERROR_ACTIVE;
    bus->node[node].rxq = 64u;
    memset(port, 0, sizeof *port);
    const tpp_can_sim_ref ref = {bus, node};
    memcpy(port->bytes, &ref, sizeof ref);
    return TPP_LINK_OK;
}

void tpp_can_sim_drop(tpp_can_sim *bus, uint32_t node, uint32_t n) {
    bus->node[node].drop = n;
}
void tpp_can_sim_corrupt(tpp_can_sim *bus, uint32_t node, uint32_t n) {
    bus->node[node].corrupt = n;
}
void tpp_can_sim_loss(tpp_can_sim *bus, uint32_t permille, uint64_t seed) {
    bus->loss_permille = permille;
    bus->rng = seed != 0u ? seed : 1u;
}
void tpp_can_sim_set_rxq(tpp_can_sim *bus, uint32_t node, uint32_t q) {
    bus->node[node].rxq = q < 1u ? 1u : (q > 64u ? 64u : q);
}
uint32_t tpp_can_sim_state(const tpp_can_sim *bus, uint32_t node) {
    return bus->node[node].state;
}
uint32_t tpp_can_sim_last_id(const tpp_can_sim *bus, uint32_t i) {
    return i >= bus->log_n || i >= TPP_CAN_SIM_LOG ? 0xFFFFFFFFu : bus->log[(bus->log_n - 1u - i) % TPP_CAN_SIM_LOG];
}

/** Puts an event in the ring of node n; a full ring loses the event (the ring is far larger than a test needs). */
void tpp_can_sim_push(tpp_can_sim_node *n, const tpp_can_event *e) {
    if (n->count >= TPP_CAN_SIM_EVENTS) {
        return;
    }
    n->ev[(n->head + n->count++) % TPP_CAN_SIM_EVENTS] = *e;
    if (e->kind == TPP_CAN_EV_FRAME) {
        n->frames_waiting++;
    }
}

/** Sets the error state of node n and queues a STATE event for it. @param n the node @param state its new TPP_CAN_* state */
static void state_event(tpp_can_sim_node *n, uint8_t state) {
    tpp_can_event e;
    memset(&e, 0, sizeof e);
    n->state = state;
    e.kind = TPP_CAN_EV_STATE;
    e.state = state;
    tpp_can_sim_push(n, &e);
}

/** Empties the transmit queue of node n: every frame is reported not sent. */
void tpp_can_sim_flush(tpp_can_sim_node *n) {
    for (uint32_t i = 0; i < n->txn; i++) {
        tpp_can_event e;
        memset(&e, 0, sizeof e);
        e.kind = TPP_CAN_EV_SENT;
        e.tag = n->txtag[i];
        tpp_can_sim_push(n, &e);
    }
    n->txn = 0;
}

void tpp_can_sim_bus_off(tpp_can_sim *bus, uint32_t node, uint32_t auto_recover, uint32_t recover_ms) {
    tpp_can_sim_node *n = &bus->node[node];
    tpp_can_sim_flush(n);
    n->tec = 256;
    n->auto_recover = (uint8_t)auto_recover;
    n->recover_at_us = auto_recover ? bus->bus_us + (uint64_t)recover_ms * 1000u : 0u;
    state_event(n, TPP_CAN_BUS_OFF);
}

void tpp_can_sim_stop(tpp_can_sim *bus, uint32_t node, int stopped) {
    tpp_can_sim_node *n = &bus->node[node];
    if (stopped) {
        tpp_can_sim_flush(n);
    }
    n->tec = 0;
    state_event(n, stopped ? TPP_CAN_STOPPED : TPP_CAN_ERROR_ACTIVE);
}

/** True when node n is on the bus and may send: attached, and error-active or error-passive. @param n the node @return non-zero when it takes part */
static int takes_part(const tpp_can_sim_node *n) {
    return n->attached && (n->state == TPP_CAN_ERROR_ACTIVE || n->state == TPP_CAN_ERROR_PASSIVE);
}

/** The arbitration key: the 11 bits of the base identifier, then the format (an 11-bit identifier wins), then the rest of the identifier. @param f the frame
 * @return its key: the lower wins */
static uint64_t key_of(const tpp_can_frame *f) {
    const uint64_t ext = (f->flags & TPP_CAN_F_EXT) != 0u;
    const uint64_t base = (ext ? f->id >> 18 : f->id) & 0x7FFu;
    return (base << 33) | (ext << 32) | f->id;
}

/** The bits of a frame on the bus, roughly: 50 (70 for CAN FD) of overhead and 8 for each data byte. @param f the frame @return its bits */
static uint32_t frame_bits(const tpp_can_frame *f) {
    return ((f->flags & TPP_CAN_F_FD) != 0u ? 70u : 50u) + 8u * f->len;
}

/** The next number of the bus's xorshift generator, for the faults a test asks for. @param bus the bus, whose generator moves on @return the number */
static uint64_t next_random(tpp_can_sim *bus) {
    bus->rng ^= bus->rng << 13;
    bus->rng ^= bus->rng >> 7;
    bus->rng ^= bus->rng << 17;
    return bus->rng;
}

/** Delivers the frame of node s to every other node that takes part, with the faults of the sender. @param bus the bus @param s the number of the sender
 * @param f the frame (a copy, which a corruption changes) */
static void deliver(tpp_can_sim *bus, uint32_t s, tpp_can_frame f) {
    tpp_can_sim_node *tx = &bus->node[s];
    int lost = tx->drop != 0u || (bus->loss_permille != 0u && next_random(bus) % 1000u < bus->loss_permille);
    if (tx->drop != 0u) {
        tx->drop--;
    }
    if (tx->corrupt != 0u && f.len != 0u) {
        tx->corrupt--;
        f.data[f.len - 1u] ^= 0x5Au;
    }
    for (uint32_t j = 0; j < TPP_CAN_SIM_NODES && !lost; j++) {
        tpp_can_sim_node *rx = &bus->node[j];
        tpp_can_event e;
        if (j == s || !takes_part(rx)) {
            continue;
        }
        memset(&e, 0, sizeof e);
        e.kind = rx->frames_waiting >= rx->rxq ? TPP_CAN_EV_OVERRUN : TPP_CAN_EV_FRAME;
        e.count = 1u;
        e.frame = f;
        tpp_can_sim_push(rx, &e);
    }
}

/** Carries the frame at the head of node s: with an ACK it is sent and delivered; with none the node counts an error and keeps the frame. @param bus the bus
 * @param s the number of the sender */
static void carry(tpp_can_sim *bus, uint32_t s) {
    tpp_can_sim_node *tx = &bus->node[s];
    int acked = 0;
    for (uint32_t j = 0; j < TPP_CAN_SIM_NODES; j++) {
        acked |= j != s && takes_part(&bus->node[j]);
    }
    if (!acked) {
        if (tx->tec < 128u) {
            tx->tec = (uint16_t)(tx->tec + 8u);
        }
        if (tx->tec >= 128u && tx->state == TPP_CAN_ERROR_ACTIVE) {
            state_event(tx, TPP_CAN_ERROR_PASSIVE);
        }
        return;
    }
    const tpp_can_frame f = tx->txq[0];
    tpp_can_event e;
    memset(&e, 0, sizeof e);
    e.kind = TPP_CAN_EV_SENT;
    e.tag = tx->txtag[0];
    e.ok = 1;
    memmove(&tx->txq[0], &tx->txq[1], (TPP_CAN_SIM_TXQ - 1u) * sizeof tx->txq[0]);
    memmove(&tx->txtag[0], &tx->txtag[1], (TPP_CAN_SIM_TXQ - 1u) * sizeof tx->txtag[0]);
    memmove(&tx->txat[0], &tx->txat[1], (TPP_CAN_SIM_TXQ - 1u) * sizeof tx->txat[0]);
    tx->txn--;
    tx->sent++;
    if (tx->tec != 0u) {
        tx->tec--;
    }
    if (tx->state == TPP_CAN_ERROR_PASSIVE && tx->tec < 128u) {
        state_event(tx, TPP_CAN_ERROR_ACTIVE);
    }
    tpp_can_sim_push(tx, &e);
    bus->log[bus->log_n++ % TPP_CAN_SIM_LOG] = f.id;
    deliver(bus, s, f);
}

void tpp_can_sim_run(tpp_can_sim *bus, uint64_t now_ms) {
    const uint64_t target = now_ms * 1000u;
    if (now_ms < bus->now_ms) {
        return;
    }
    bus->now_ms = now_ms;
    for (;;) {
        uint32_t best = TPP_CAN_SIM_NODES;
        uint64_t best_key = BIG, first = BIG;
        for (uint32_t j = 0; j < TPP_CAN_SIM_NODES; j++) {
            tpp_can_sim_node *n = &bus->node[j];
            if (n->state == TPP_CAN_BUS_OFF && n->auto_recover && n->recover_at_us != 0u && n->recover_at_us <= bus->bus_us) {
                n->tec = 0;
                n->recover_at_us = 0;
                state_event(n, TPP_CAN_ERROR_ACTIVE);
            }
            if (!takes_part(n) || n->txn == 0u) {
                continue;
            }
            if (n->txat[0] < first) {
                first = n->txat[0];
            }
            if (n->txat[0] <= bus->bus_us && key_of(&n->txq[0]) < best_key) {
                best_key = key_of(&n->txq[0]);
                best = j;
            }
        }
        if (best == TPP_CAN_SIM_NODES) {
            bus->bus_us = first != BIG && first < target ? first : target;
            if (first == BIG || first >= target) {
                return;
            }
            continue;
        }
        const uint32_t bits = frame_bits(&bus->node[best].txq[0]);
        const uint64_t end = bus->bus_us + (uint64_t)bits * 1000000u / bus->bit_rate;
        if (end > target) {
            return;
        }
        bus->bus_us = end;
        bus->bits += bits;
        carry(bus, best);
    }
}
