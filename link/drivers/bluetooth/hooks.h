// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/bluetooth/hooks.h
 * The three hooks that the Bluetooth binding gives to the conn layer
 * (link/drivers/conn/conn.h, tpp_link_conn_hooks): events, wait and wake. The functions
 * are public so that a test can call them on the slot of a conn; an application never
 * does, tpp_link_conn_step does. The binding's transport operations (send, receive) are
 * in the conn's ops.
 * @ingroup link_bluetooth */
#ifndef TPP_LINK_DRIVERS_BLUETOOTH_HOOKS_H_
#define TPP_LINK_DRIVERS_BLUETOOTH_HOOKS_H_

#include <stdint.h>

#include "link/drivers/conn/conn.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The events hook: state is the slot of the conn (conn.slot.bytes). 1 and *event filled
 * (UP with the unit size, UNIT, DOWN); 0 none now; stops at a received unit. @param state
 * the slot of the conn @param event receives the event @return 1 and the event, 0 when
 * none now, or a negative error */
int32_t tpp_bt_events(void *state, tpp_link_conn_event *event);

/** The wait hook: sleeps on the binding's signal until a record may be there or until_ms;
 * returns at once when something is waiting; may return early. @param state the slot of
 * the conn @param until_ms the time to wake at the latest, in ms @return the wait hook */
int32_t tpp_bt_wait(void *state, uint64_t until_ms);

/**
 * The wake hook (api.md section 7.2): wakes the binding's signal, the one that
 tpp_bt_post wakes, so that a wait that sleeps ends and a wait that comes next returns at
 once. Any task and
 * any interrupt handler; no allocation. OK; INVALID_ARGUMENT for an empty slot. The
 binding must outlive the call: stop the interrupt before the conn is closed.
 @param state the slot of the conn @return the wake hook (api.md section 7.2) */
int32_t tpp_bt_wake(void *state);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_DRIVERS_BLUETOOTH_HOOKS_H_ */
