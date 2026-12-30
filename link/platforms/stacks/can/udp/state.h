// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/platforms/stacks/can/udp/state.h
 * TEST ONLY: what the two files of the UDP CAN port share: the state in the bytes of a tpp_can, which port.c opens and closes and port_io.c sends and receives with.
 * Not for applications: they use udp.h.
 * @ingroup link_stacks */
#ifndef TPP_LINK_PLATFORMS_STACKS_CAN_UDP_STATE_H_
#define TPP_LINK_PLATFORMS_STACKS_CAN_UDP_STATE_H_

#include <stddef.h>
#include <stdint.h>

#include "link/platforms/stacks/can/udp/udp.h"

/** SENT events that wait for tpp_can_next; the driver writes one frame at a time, so a few are enough. */
#define TPP_CAN_UDP_TAGS 4u

/** What the 64 bytes of a port hold. */
typedef struct tpp_can_udp_state {
    int32_t fd;                     /**< the socket; -1 closed */
    uint8_t head;                   /**< the oldest waiting tag */
    uint8_t count;                  /**< how many tags wait */
    uint8_t open;                   /**< the port is open */
    uint8_t pad_;                   /**< padding */
    uint32_t tag[TPP_CAN_UDP_TAGS]; /**< the tags of the frames written, oldest first from head */
} tpp_can_udp_state;

/** The state of an open port, or NULL. @param c the port @return its state, or NULL when it is closed */
static inline tpp_can_udp_state *tpp_can_udp_state_of(const tpp_can *c) {
    tpp_can_udp_state *s = (tpp_can_udp_state *)(void *)((tpp_can *)c)->bytes;
    return s->open != 0u ? s : NULL;
}

#endif /* TPP_LINK_PLATFORMS_STACKS_CAN_UDP_STATE_H_ */
