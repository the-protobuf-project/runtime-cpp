/**
 * @file hooks.h
 * The two hooks that the Bluetooth binding gives to the conn layer (link/drivers/conn/conn.h, tpp_link_conn_hooks): events and wait. The
 * functions are public so that a test can call them on the slot of a conn; an application never does, tpp_link_conn_step does.
 * The binding's transport operations (send, receive) are in the conn's ops.
 */
#ifndef TPP_LINK_DRIVERS_BLUETOOTH_HOOKS_H_
#define TPP_LINK_DRIVERS_BLUETOOTH_HOOKS_H_

#include <stdint.h>

#include "link/drivers/conn/conn.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The events hook: state is the slot of the conn (conn.slot.bytes). 1 and *event filled (UP with the unit size, UNIT, DOWN); 0 none now; stops at a received unit. */
int32_t tpp_bt_events(void *state, tpp_link_conn_event *event);

/** The wait hook: sleeps on the binding's signal until a record may be there or until_ms; returns at once when something is waiting; may return early. */
int32_t tpp_bt_wait(void *state, uint64_t until_ms);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_DRIVERS_BLUETOOTH_HOOKS_H_ */
