// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/platforms/stacks/can/sim/sim.h
 * The simulated CAN bus (api.md section 7.4, "The simulated bus"): for tests only, nothing of the system. Several nodes, each a tpp_can port (sim_port.c implements the port
 * functions of can.h over it), arbitration by identifier, the ACK slot, the error counts and states, a receive queue of q frames that overruns, loss, corruption, bus-off with
 * automatic or manual recovery. The time is virtual: the test calls tpp_can_sim_run with the time of the step it is about to run. A bus has bits (an estimate, no stuff bits) and
 * the ids of the frames it carried, so a test can compare the time of a unit with the table of spec.md 4.8. Not for a product; no allocation, no global.
 * @ingroup link_stacks */
#ifndef TPP_LINK_PLATFORMS_STACKS_CAN_SIM_SIM_H_
#define TPP_LINK_PLATFORMS_STACKS_CAN_SIM_SIM_H_

#include <stdint.h>

#include "link/platforms/stacks/can/can.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The most nodes on one simulated bus. */
#define TPP_CAN_SIM_NODES 4u
/** The frames a node holds for the bus (its transmit queue). */
#define TPP_CAN_SIM_TXQ 8u
/** The events a node holds for the application: frames, confirmations and state changes. */
#define TPP_CAN_SIM_EVENTS 128u
/** The ids of the latest frames that the bus carried. */
#define TPP_CAN_SIM_LOG 256u

/** One node of the bus. Fields are the model's business: read them through the functions below. */
typedef struct tpp_can_sim_node {
    tpp_can_frame txq[TPP_CAN_SIM_TXQ];      /**< the frames to send, oldest first */
    uint32_t txtag[TPP_CAN_SIM_TXQ];         /**< the tag of each */
    uint64_t txat[TPP_CAN_SIM_TXQ];          /**< when each was written (us) */
    tpp_can_event ev[TPP_CAN_SIM_EVENTS];    /**< the events, oldest at head */
    uint64_t recover_at_us;                  /**< automatic recovery from bus-off at this time (0: manual only) */
    uint32_t head;                           /**< the ring of events: where the oldest is */
    uint32_t count;                          /**< the ring of events: how many it holds */
    uint32_t txn;                            /**< the frames in txq */
    uint32_t frames_waiting;                 /**< FRAME events in the ring */
    uint32_t rxq;                            /**< the most FRAME events the node holds (q) */
    uint32_t drop;                           /**< frames of this node to lose next */
    uint32_t corrupt;                        /**< frames of this node to corrupt next */
    uint32_t sent;                           /**< frames it sent */
    uint16_t tec;                            /**< its transmit error count */
    uint8_t state;                           /**< TPP_CAN_* */
    uint8_t attached;                        /**< attached to a port */
    uint8_t classic_only;                    /**< no FD */
    uint8_t auto_recover;                    /**< the controller recovers by itself */
} tpp_can_sim_node;

/** The bus. Zero it, then tpp_can_sim_init. */
typedef struct tpp_can_sim {
    tpp_can_sim_node node[TPP_CAN_SIM_NODES];  /**< the nodes */
    uint64_t now_ms;                           /**< the virtual time */
    uint64_t bus_us;                           /**< the time the bus has reached, in microseconds */
    uint64_t bits;                             /**< the bits carried (an estimate) */
    uint64_t rng;                              /**< the state of the random generator */
    uint32_t bit_rate;                         /**< bits per second */
    uint32_t loss_permille;                    /**< the chance in a thousand that a frame is lost to every other node */
    uint32_t log_n;                            /**< frames carried: log[i % TPP_CAN_SIM_LOG] is the id of frame i */
    uint32_t log[TPP_CAN_SIM_LOG];             /**< their identifiers */
} tpp_can_sim;

/** Starts a bus at bit_rate bits per second (0: 500000), time 0, every node detached. @param bus the bus @param bit_rate its bits per second, 0 for 500000 */
void tpp_can_sim_init(tpp_can_sim *bus, uint32_t bit_rate);

/** Makes node (0 to TPP_CAN_SIM_NODES - 1) a port: error active, a receive queue of 64 frames. OK; INVALID_ARGUMENT; BAD_STATE when taken. @param bus the bus
 * @param node the number of the node @param port the port it becomes @return TPP_LINK_OK, or an error code as above */
int32_t tpp_can_sim_attach(tpp_can_sim *bus, uint32_t node, tpp_can *port);

/** Advances the virtual time to now_ms and carries every frame that is complete by then (arbitration, ACK, delivery, errors). Time does not go back. @param bus the bus
 * @param now_ms the new virtual time, in milliseconds */
void tpp_can_sim_run(tpp_can_sim *bus, uint64_t now_ms);

/** The next n frames that node sends are acknowledged and reported sent and reach no other node. @param bus the bus @param node the number of the node
 * @param n how many frames */
void tpp_can_sim_drop(tpp_can_sim *bus, uint32_t node, uint32_t n);

/** The next n frames that node sends reach the others with the last data byte changed (a corruption that the frame CRC does not see). @param bus the bus
 * @param node the number of the node @param n how many frames */
void tpp_can_sim_corrupt(tpp_can_sim *bus, uint32_t node, uint32_t n);

/** Every frame is lost to all other nodes with the chance permille in a thousand (a generator seeded with seed). @param bus the bus @param permille the chance in a thousand
 * @param seed the seed of the generator (0 is taken as 1) */
void tpp_can_sim_loss(tpp_can_sim *bus, uint32_t permille, uint64_t seed);

/** The receive queue of node holds q frames (1 to 64); a frame that finds it full is an overrun. @param bus the bus @param node the number of the node
 * @param q the frames it holds, kept within 1 to 64 */
void tpp_can_sim_set_rxq(tpp_can_sim *bus, uint32_t node, uint32_t q);

/** Node goes bus-off now: its queued frames are dropped; it recovers after recover_ms when auto_recover is 1, else when the application calls tpp_can_recover.
 * @param bus the bus @param node the number of the node @param auto_recover 1 when it recovers by itself @param recover_ms when it does, in milliseconds */
void tpp_can_sim_bus_off(tpp_can_sim *bus, uint32_t node, uint32_t auto_recover, uint32_t recover_ms);

/** Stops node (1) or starts it again (0): a stopped controller takes no part in the bus and sets no ACK. @param bus the bus @param node the number of the node
 * @param stopped non-zero to stop it, 0 to start it again */
void tpp_can_sim_stop(tpp_can_sim *bus, uint32_t node, int stopped);

/** The state of node: TPP_CAN_*. @param bus the bus @param node the number of the node @return its TPP_CAN_* state */
uint32_t tpp_can_sim_state(const tpp_can_sim *bus, uint32_t node);

/** The identifier of the i-th latest frame the bus carried (0 is the latest); 0xFFFFFFFF when there is none. @param bus the bus @param i which frame, 0 for the latest
 * @return its identifier, or 0xFFFFFFFF */
uint32_t tpp_can_sim_last_id(const tpp_can_sim *bus, uint32_t i);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_PLATFORMS_STACKS_CAN_SIM_SIM_H_ */
