// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/can/socketcan/port.h
 * NOT RUN: what the two files of the CAN port on Linux SocketCAN share: the state of the
 * port in the bytes of a tpp_can. socketcan.c opens, sets up and closes the socket;
 * socketcan_io.c sends, reads the frames and waits. Not for applications: they use can.h.
 * @ingroup link_stacks */
#ifndef TPP_LINK_PLATFORMS_STACKS_CAN_SOCKETCAN_PORT_H_
#define TPP_LINK_PLATFORMS_STACKS_CAN_SOCKETCAN_PORT_H_

#include <stdint.h>

#include "link/platforms/stacks/can/can.h"

/** The state of the port, kept in the bytes of tpp_can. */
typedef struct tpp_socketcan_port {
    int fd;            /**< the socket, -1 when closed */
    int owned;         /**< 1: tpp_can_close closes the socket */
    uint8_t state;     /**< the state of the controller as the error frames told */
    uint8_t fd_frames; /**< whether FD frames are on */
    uint8_t sent_owed; /**< a SENT event is owed to the application */
    uint32_t sent_tag; /**< its tag */
} tpp_socketcan_port;

/** The port's own state, in the bytes of the handle. @param c the port @return its state
 */
static inline tpp_socketcan_port *tpp_socketcan_of(tpp_can *c) {
    return (tpp_socketcan_port *)(void *)c->bytes;
}

#endif /* TPP_LINK_PLATFORMS_STACKS_CAN_SOCKETCAN_PORT_H_ */
