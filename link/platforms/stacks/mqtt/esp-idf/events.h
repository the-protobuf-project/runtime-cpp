// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/mqtt/esp-idf/events.h
 * NOT RUN, NOT COMPILED. What the two files of the MQTT client port over esp-mqtt share:
 * the handler of the events of esp-mqtt and the next call of the table, both in
 * mqtt_esp_events.c, which mqtt_esp.c registers and puts in the table. Not for
 * applications: they use mqtt_esp.h.
 * @ingroup link_stacks */
#ifndef TPP_LINK_PLATFORMS_STACKS_MQTT_ESP_IDF_EVENTS_H_
#define TPP_LINK_PLATFORMS_STACKS_MQTT_ESP_IDF_EVENTS_H_

#include <stdint.h>

#include "link/platforms/stacks/mqtt/esp-idf/mqtt_esp.h"

/** The handler of esp-mqtt (event task): copies what the port needs out of the event into
 * the ring of the client. @param arg the client (struct tpp_emq)
 * @param base the event base (unused) @param id the esp-mqtt event id @param data the
 * esp-mqtt event */
void tpp_emq_on_event(void *arg, esp_event_base_t base, int32_t id, void *data);

/** Port next event: takes the oldest event of the ring; 1 with *event filled, 0 when the
 * ring is empty. @param u the client @param event receives the event @return 1 or 0 */
int32_t tpp_emq_next(void *u, tpp_mqtt_event *event);

#endif /* TPP_LINK_PLATFORMS_STACKS_MQTT_ESP_IDF_EVENTS_H_ */
