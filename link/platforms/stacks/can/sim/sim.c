// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/can/sim/sim.c
 * The bus of the simulated CAN: its nodes, the faults a test asks for and the queue of
 * events of each node. The time of the bus (arbitration, the ACK slot, error counts,
 * delivery) is in sim_run.c. See sim.h.
 * @ingroup link_stacks */
#include <string.h>

#include "link/platforms/stacks/can/sim/sim_node.h"
#include "tpp/link/codes.h"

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
    return i >= bus->log_n || i >= TPP_CAN_SIM_LOG
               ? 0xFFFFFFFFu
               : bus->log[(bus->log_n - 1u - i) % TPP_CAN_SIM_LOG];
}

/** Puts an event in the ring of node n; a full ring loses the event (the ring is far
 * larger than a test needs). */
void tpp_can_sim_push(tpp_can_sim_node *n, const tpp_can_event *e) {
    if (n->count >= TPP_CAN_SIM_EVENTS) {
        return;
    }
    n->ev[(n->head + n->count++) % TPP_CAN_SIM_EVENTS] = *e;
    if (e->kind == TPP_CAN_EV_FRAME) {
        n->frames_waiting++;
    }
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
