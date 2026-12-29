// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/platforms/stacks/mqtt/client/state.h
 * Internal to the minimal MQTT client: the states of a connection and the few functions that client.c and receive.c share. Not a public interface.
 * @ingroup link_stacks */
#ifndef TPP_LINK_PLATFORMS_STACKS_MQTT_CLIENT_STATE_H_
#define TPP_LINK_PLATFORMS_STACKS_MQTT_CLIENT_STATE_H_

#include <stdint.h>

#include "link/platforms/stacks/mqtt/client/client.h"

#ifdef __cplusplus
extern "C" {
#endif

/** State: no connection. */
#define S_CLOSED 0u
/** State: the TCP connection is being made; the CONNECT waits to be written. */
#define S_CONNECTING 1u
/** State: the TCP connection is up and the CONNECT was written or is being written. */
#define S_OPEN 2u

/** Closes the connection and forgets everything of it. */
void tpp_mqtt_client_shut(tpp_mqtt_client *c);

/** Whether a packet is still being written. */
int tpp_mqtt_client_busy(const tpp_mqtt_client *c);

/** Takes the packet of n bytes that was written to tx (a negative n is its error, TOO_LARGE for a buffer too small) and starts to send it. */
int32_t tpp_mqtt_client_start(tpp_mqtt_client *c, int32_t n);

/** The next event of the port (the table's next): reads, writes what is pending, the keep-alive. */
int32_t tpp_mqtt_client_next(void *user, tpp_mqtt_event *event);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_PLATFORMS_STACKS_MQTT_CLIENT_STATE_H_ */
