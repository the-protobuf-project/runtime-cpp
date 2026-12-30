// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/platforms/stacks/can/esp-idf/state.h
 * NOT RUN: what the two files of the CAN port on the TWAI controller of the ESP32-S3 share (see twai.c): the state of the one controller, and the ring of events that its
 * interrupts fill. twai.c makes and deletes the node and holds the callbacks; twai_io.c sends, takes the events and waits. Not for applications: they use can.h.
 * @ingroup link_stacks */
#ifndef TPP_LINK_PLATFORMS_STACKS_CAN_ESP_IDF_STATE_H_
#define TPP_LINK_PLATFORMS_STACKS_CAN_ESP_IDF_STATE_H_

#include <stdint.h>

#include "esp_twai.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "link/platforms/stacks/can/can.h"

/** The events the ring holds. */
#define TPP_TWAI_RING 32u

/** The one TWAI controller: its node, the ring of events, the frame in flight and the error state. */
typedef struct tpp_twai_state {
    twai_node_handle_t node;            ///< the TWAI node that tpp_can_open made
    SemaphoreHandle_t signal;           ///< given by the interrupts, taken by tpp_can_wait
    tpp_can_event ring[TPP_TWAI_RING];  ///< the events
    volatile uint32_t head;             ///< the callbacks write at head (ISR)
    volatile uint32_t tail;             ///< the application reads at tail
    volatile uint32_t dropped;          ///< the events lost to a full ring
    twai_frame_t tx;                    ///< the frame in flight
    uint8_t tx_data[8];                 ///< its data
    uint32_t tx_tag;                    ///< its tag
    volatile uint8_t tx_busy;           ///< a frame is in flight
    volatile uint8_t state;             ///< the error state (TPP_CAN_*)
} tpp_twai_state;

/** The one TWAI controller (defined in twai.c): one controller, so one state, for the interrupts too. */
extern tpp_twai_state tpp_twai;

/** Adds an event to the ring (from an interrupt); a full ring counts the drop, which tpp_can_next reports as one OVERRUN. @param e the event */
void tpp_twai_push(const tpp_can_event *e);

#endif /* TPP_LINK_PLATFORMS_STACKS_CAN_ESP_IDF_STATE_H_ */
