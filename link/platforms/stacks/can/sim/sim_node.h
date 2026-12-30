// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/can/sim/sim_node.h
 * What the three files of the simulated CAN share: the bus (sim.c and its time,
 * sim_run.c) and the port on it (sim_port.c). Not for applications: they use sim.h.
 * @ingroup link_stacks */
#ifndef TPP_LINK_PLATFORMS_STACKS_CAN_SIM_SIM_NODE_H_
#define TPP_LINK_PLATFORMS_STACKS_CAN_SIM_SIM_NODE_H_

#include "link/platforms/stacks/can/sim/sim.h"

/** What a port keeps in its bytes: the bus, NULL for a closed port, and the number of its
 * node. */
typedef struct tpp_can_sim_ref {
    tpp_can_sim *bus; /**< The bus. */
    uint32_t node;    /**< The node on it. */
} tpp_can_sim_ref;

/** Puts an event at the end of the queue of the node. @param n the node @param e the
 * event */
void tpp_can_sim_push(tpp_can_sim_node *n, const tpp_can_event *e);
/** Ends every frame that the node still has to send, each with its event. @param n the
 * node */
void tpp_can_sim_flush(tpp_can_sim_node *n);

#endif /* TPP_LINK_PLATFORMS_STACKS_CAN_SIM_SIM_NODE_H_ */
