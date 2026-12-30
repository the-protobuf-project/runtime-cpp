// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/can/src/engine.h
 * What the CAN driver does between the port and the ISO-TP engine, in one pass
 * (spec.md 4.8): the port's events, the timers, the next frame to the port. Internal to
 * the driver.
 * @ingroup link_can */
#ifndef TPP_LINK_DRIVERS_CAN_ENGINE_H_
#define TPP_LINK_DRIVERS_CAN_ENGINE_H_

#include "link/drivers/can/can.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The tag of a data frame (a SF, an FF or a CF) in the port's SENT event. */
#define TPP_CAN_TAG_DATA 1u
/** The tag of an FC frame in the port's SENT event. */
#define TPP_CAN_TAG_FC 2u

/** Sets up the engines and the state of a link from valid options (no check here); the
 * transport is up at the first pass. @param st the state of the driver @param o the
 * options, already checked @return TPP_LINK_OK, or the refusal of the ISO-TP engine */
int32_t tpp_can_drv_init(tpp_link_can_state *st, const tpp_link_can_options *o);

/** One pass at the time of the port: takes the port's events, runs the timers and hands
 * the port the next frame when it has none. @param st the state of the driver */
void tpp_can_drv_pass(tpp_link_can_state *st);
/** The pass of offer and take: as tpp_can_drv_pass, but it never gives up waiting for
 * Link to take a unit that filled the hand-over (hand.c). @param st the state of the
 * driver */
void tpp_can_drv_pass_inner(tpp_link_can_state *st);

/** The time the driver next needs a pass (a timer, STmin, a recovery), UINT64_MAX when
 * none. @param st the state of the driver @return the time in ms, or UINT64_MAX */
uint64_t tpp_can_drv_due(const tpp_link_can_state *st);

/** Starts sending a unit of 1 to U bytes (copied): a pass, then OK; INVALID_ARGUMENT for
 * a bad length, BAD_STATE while the transport is down, WOULD_BLOCK while a unit is on its
 * way. @param st the state of the driver @param unit the unit @param len its bytes
 * @return TPP_LINK_OK, or an error code as above */
int32_t tpp_can_drv_offer(tpp_link_can_state *st, const uint8_t *unit, uint32_t len);

/** A pass, then the oldest complete unit that waits for Link into buf: *len is its
 * length, 0 for none; BUFFER_TOO_SMALL (the unit stays) when cap is below it (hand.c).
 * @param st the state of the driver @param buf receives the unit @param cap its bytes
 * @param len receives the unit's length @return TPP_LINK_OK, or BUFFER_TOO_SMALL */
int32_t tpp_can_drv_take(tpp_link_can_state *st, uint8_t *buf, uint32_t cap,
                         uint32_t *len);

/** 1 when the hand-over has room for one more complete unit (fewer than H wait).
 * @param st the state of the driver @return 1 when there is room, else 0 */
int tpp_can_hand_room(const tpp_link_can_state *st);

/** Before a frame goes to the receiver: when it is idle and there is room, it will
 * assemble in the next free slot. @param st the state of the driver */
void tpp_can_hand_prepare(tpp_link_can_state *st);

/** The receiver completed a unit of len bytes in the slot it was given: it now waits for
 * Link. @param st the state of the driver @param len the unit's bytes */
void tpp_can_hand_put(tpp_link_can_state *st, uint32_t len);

/** A transport down: every unit that waited is dropped. @param st the state of the driver
 */
void tpp_can_hand_clear(tpp_link_can_state *st);

/**
 * Gives the port the next frame, when it has none: the FC first, then the data frame that
 * the port refused last time, then the next frame of the unit (out.c). A write that the
 * port refuses is answered as spec.md 4.8 says ("A frame that the port refuses"):
 * WOULD_BLOCK keeps the frame to offer again at the next ms, with N_As (N_Ar) running
 * from the first offer; UNSUPPORTED ends the transfer (the reception, for an FC) and
 * counts CAN_N_AS (CAN_N_AR); any other error (IO) ends it and counts nothing. @param st
 * the state of the driver @param now the time now, in ms
 */
void tpp_can_drv_out(tpp_link_can_state *st, uint64_t now);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_DRIVERS_CAN_ENGINE_H_ */
