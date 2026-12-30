// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/mqtt/zephyr/events.h
 * NOT RUN. What the two files of the MQTT client port over the MQTT library of Zephyr
 * share: the callback of the library and the next call of the table, both in
 * mqtt_events.c, which mqtt.c sets on the client and puts in the table. Not for
 * applications: they use mqtt_zephyr.h.
 * @ingroup link_stacks */
#ifndef TPP_LINK_PLATFORMS_STACKS_MQTT_ZEPHYR_EVENTS_H_
#define TPP_LINK_PLATFORMS_STACKS_MQTT_ZEPHYR_EVENTS_H_

#include <stdint.h>
#include <zephyr/net/mqtt.h>

#include "link/platforms/stacks/mqtt/zephyr/mqtt_zephyr.h"

/** The callback of the library: turns an event of Zephyr into one of the port; at most
 * one is kept, because mqtt_input reads one packet. @param c the client of the library
 * @param e the event of the library */
void tpp_zmq_on_event(struct mqtt_client *c, const struct mqtt_evt *e);

/** Port next event: reads the socket without waiting, turns a broken or silent connection
 * into a LOST event, and gives the event that tpp_zmq_on_event kept; 1 with *event
 * filled, else 0. @param u the client @param event receives the event @return 1 or 0 */
int32_t tpp_zmq_next(void *u, tpp_mqtt_event *event);

#endif /* TPP_LINK_PLATFORMS_STACKS_MQTT_ZEPHYR_EVENTS_H_ */
