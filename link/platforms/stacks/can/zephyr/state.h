// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/platforms/stacks/can/zephyr/state.h
 * NOT RUN: what the two files of the CAN port on a Zephyr CAN controller share (see can.c): the state of the one controller, and the ring of events that its callbacks fill.
 * can.c starts and stops the controller; can_io.c sends, takes the events and waits. Not for applications: they use can.h.
 * @ingroup link_stacks */
#ifndef TPP_LINK_PLATFORMS_STACKS_CAN_ZEPHYR_STATE_H_
#define TPP_LINK_PLATFORMS_STACKS_CAN_ZEPHYR_STATE_H_

#include <stdint.h>
#include <zephyr/device.h>
#include <zephyr/drivers/can.h>
#include <zephyr/kernel.h>

#include "link/platforms/stacks/can/can.h"

/** The events the ring holds. */
#define TPP_ZCAN_RING 32u

/** The one controller: its device, the ring of events, the frame in flight, the error state and the filter. */
typedef struct tpp_zcan_state {
    const struct device *dev;                   ///< the controller that tpp_can_open started
    struct can_state_change_callback state_cb;  ///< the registration of on_state
    struct k_sem signal;                        ///< given by tpp_zcan_push, taken by tpp_can_wait
    struct k_spinlock lock;                     ///< guards the ring
    tpp_can_event ring[TPP_ZCAN_RING];          ///< the events
    uint32_t head;                              ///< where tpp_zcan_push writes
    uint32_t tail;                              ///< where tpp_can_next reads
    uint32_t dropped;                           ///< the events lost to a full ring
    uint32_t tx_tag;                            ///< the tag of the frame in flight
    uint8_t tx_busy;                            ///< a frame is in flight
    uint8_t state;                              ///< the error state (TPP_CAN_*)
    uint8_t fd;                                 ///< the controller runs in CAN FD mode
    int filter_id;                              ///< the id of the receive filter, -1 when none
} tpp_zcan_state;

/** The one controller (defined in can.c): one controller, so one state, for the callbacks too. */
extern tpp_zcan_state tpp_zcan;

/** Adds an event to the ring under the spinlock and wakes the waiting task; a full ring counts the drop, reported as one OVERRUN. @param e the event */
void tpp_zcan_push(const tpp_can_event *e);

#endif /* TPP_LINK_PLATFORMS_STACKS_CAN_ZEPHYR_STATE_H_ */
