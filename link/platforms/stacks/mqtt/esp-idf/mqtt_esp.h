// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/platforms/stacks/mqtt/esp-idf/mqtt_esp.h
 * NOT RUN, NOT COMPILED. The MQTT client port over esp-mqtt of ESP-IDF (mqtt_esp.c in this folder): the state of one client and the function that fills the table of the port.
 * The headers of esp-mqtt are not on this machine (ESP-IDF 6 of ~/.platformio has no mqtt component), so every name of its API in mqtt_esp.c is from memory and unchecked.
 * @ingroup link_stacks */
#ifndef TPP_LINK_PLATFORMS_STACKS_MQTT_ESP_IDF_MQTT_ESP_H_
#define TPP_LINK_PLATFORMS_STACKS_MQTT_ESP_IDF_MQTT_ESP_H_

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "mqtt_client.h"

#include "link/platforms/stacks/mqtt/mqtt.h"

/** The largest payload and topic that one event holds (the unit size C of the driver is at most the payload). Override with a -D. */
#ifndef TPP_EMQ_UNIT_MAX
#define TPP_EMQ_UNIT_MAX 1100
#endif
/** The longest topic name kept for an event. */
#ifndef TPP_EMQ_TOPIC_MAX
#define TPP_EMQ_TOPIC_MAX 210
#endif
/** Events that wait for the loop of the application (the event task of esp-mqtt puts them, tpp_mqtt_ops.next takes them). */
#define TPP_EMQ_EVENTS 4

/** One event copied out of the task of esp-mqtt. */
struct tpp_emq_event {
    tpp_mqtt_event ev;                          /**< The event of the port; its pointers point into topic and payload below. */
    uint8_t topic[TPP_EMQ_TOPIC_MAX];           /**< The topic of a MESSAGE. */
    uint8_t payload[TPP_EMQ_UNIT_MAX];          /**< The payload of a MESSAGE, assembled from the pieces that esp-mqtt gives. */
};

/** The state of one client of the port. */
struct tpp_emq {
    esp_mqtt_client_handle_t client;            /**< The client of esp-mqtt, or NULL. */
    SemaphoreHandle_t lock;                     /**< Guards the ring of events (static allocation: xSemaphoreCreateMutexStatic). */
    StaticSemaphore_t lock_storage;             /**< The storage of lock. */
    struct tpp_emq_event ring[TPP_EMQ_EVENTS];  /**< The events. */
    uint32_t head;                              /**< The oldest event. */
    uint32_t count;                             /**< How many events wait. */
    uint32_t receive_max;                       /**< The Receive Maximum of CONNECT. */
    char uri[48];                               /**< The broker as "mqtt://a.b.c.d:port", kept for esp-mqtt. */
    char client_id[65];                         /**< The client identifier, kept for esp-mqtt. */
};

/** Clears e and fills the table ops of the port with it; e must outlive the driver. @param e the state of the client @param ops receives the table of the port */
void tpp_emq_ops(struct tpp_emq *e, tpp_mqtt_ops *ops);

#endif /* TPP_LINK_PLATFORMS_STACKS_MQTT_ESP_IDF_MQTT_ESP_H_ */
