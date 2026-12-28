/**
 * @file engine.h
 * What the CAN driver does between the port and the ISO-TP engine, in one pass (spec.md 4.8): the port's events, the timers, the next frame to the port. Internal to the driver.
 */
#ifndef TPP_LINK_DRIVERS_CAN_ENGINE_H_
#define TPP_LINK_DRIVERS_CAN_ENGINE_H_

#include "link/drivers/can/can.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Sets up the engines and the state of a link from valid options (no check here); the transport is up at the first pass. */
int32_t tpp_can_drv_init(tpp_link_can_state *st, const tpp_link_can_options *o);

/** One pass at the time of the port: takes the port's events, runs the timers and hands the port the next frame when it has none. */
void tpp_can_drv_pass(tpp_link_can_state *st);

/** The time the driver next needs a pass (a timer, STmin, a recovery), UINT64_MAX when none. */
uint64_t tpp_can_drv_due(const tpp_link_can_state *st);

/** Starts sending a unit of 1 to U bytes (copied): a pass, then OK; INVALID_ARGUMENT for a bad length, BAD_STATE while the transport is down, WOULD_BLOCK while a unit is on its way. */
int32_t tpp_can_drv_offer(tpp_link_can_state *st, const uint8_t *unit, uint32_t len);

/** A pass, then the oldest complete unit that waits for Link into buf: *len is its length, 0 for none; BUFFER_TOO_SMALL (the unit stays) when cap is below it. */
int32_t tpp_can_drv_take(tpp_link_can_state *st, uint8_t *buf, uint32_t cap, uint32_t *len);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_DRIVERS_CAN_ENGINE_H_ */
