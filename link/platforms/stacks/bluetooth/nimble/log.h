// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/bluetooth/nimble/log.h
 * The log of the NimBLE port, so that a log of the board alone explains a failed link:
 * the connection, the disconnect with its reason, the MTU, the subscription, the
 * advertising and the changes of encryption and pairing that the port sees, one line each
 * at info level, tag "tpp-bt". It is compiled in by one setting, CONFIG_TPP_LINK_BT_LOG
 * (Kconfig of the board's component, off by default; sdkconfig.defaults of
 * examples/esp32s3 turns it on). Off, the two calls below are empty and no code or data
 * of the log is built. The lines are written by the task that raised the event (NimBLE's
 * host task, mostly): the port allocates nothing for them and waits for nothing of its
 * own, but the console of ESP-IDF may wait for its lock and its transmit buffer, as it
 * does for NimBLE's own lines in that task.
 * @ingroup link_stacks */
#ifndef TPP_LINK_PLATFORMS_STACKS_BLUETOOTH_NIMBLE_LOG_H_
#define TPP_LINK_PLATFORMS_STACKS_BLUETOOTH_NIMBLE_LOG_H_

#include "sdkconfig.h"

#include "link/platforms/stacks/bluetooth/nimble/state.h"

#if defined(CONFIG_TPP_LINK_BT_LOG) && CONFIG_TPP_LINK_BT_LOG
/** 1 when the log is built (CONFIG_TPP_LINK_BT_LOG), else 0. */
#define TPP_NIMBLE_LOG 1

/** Logs the GAP event e (connect, disconnect, subscribe, MTU, advertising complete,
 * encryption, pairing) of the port s; any other event writes nothing. */
void tpp_nimble_log_event(const tpp_nimble_state *s, const struct ble_gap_event *e);

/** Logs the result of starting advertising: rc is the stack's code, 0 for started and
 * BLE_HS_EALREADY for already running. */
void tpp_nimble_log_advertise(int rc);
#else
/** 1 when the log is built (CONFIG_TPP_LINK_BT_LOG), else 0. */
#define TPP_NIMBLE_LOG 0
/** Empty when the log is not built: the arguments are not evaluated. */
#define tpp_nimble_log_event(s, e) ((void)0)
/** Empty when the log is not built: the argument is not evaluated. */
#define tpp_nimble_log_advertise(rc) ((void)0)
#endif

#endif /* TPP_LINK_PLATFORMS_STACKS_BLUETOOTH_NIMBLE_LOG_H_ */
