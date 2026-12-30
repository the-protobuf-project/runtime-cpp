// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/platforms/stacks/mqtt/zephyr/mqtt_zephyr.h
 * NOT RUN. The MQTT client port over the MQTT library of Zephyr (mqtt.c in this folder): the state of one client and the function that fills the table of the port. See
 * mqtt.c for what it relies on and link/platforms/ports.md for what was and was not checked.
 * @ingroup link_stacks */
#ifndef TPP_LINK_PLATFORMS_STACKS_MQTT_ZEPHYR_MQTT_ZEPHYR_H_
#define TPP_LINK_PLATFORMS_STACKS_MQTT_ZEPHYR_MQTT_ZEPHYR_H_

#include <zephyr/net/mqtt.h>
#include <zephyr/net/socket.h>

#include "link/platforms/stacks/mqtt/mqtt.h"

/** The size of the receive and the transmit buffer of the library: a packet of the binding must fit (the unit, the topic and some bytes). Override with a -D. */
#ifndef TPP_ZMQ_BUF
#define TPP_ZMQ_BUF 1400
#endif
/** The largest payload that is read from the library (the unit size C of the driver, at most). */
#ifndef TPP_ZMQ_UNIT_MAX
#define TPP_ZMQ_UNIT_MAX 1100
#endif
/** The longest topic name that is kept for an event. */
#ifndef TPP_ZMQ_TOPIC_MAX
#define TPP_ZMQ_TOPIC_MAX 210
#endif

/** The state of one client of the port: the library's client, its buffers, one event at a time (mqtt_input handles one packet), and the identifiers. */
struct tpp_zmq {
    struct mqtt_client client;                  /**< the client of the library */
    struct net_sockaddr_in broker;              /**< the broker, resolved from "a.b.c.d:port" */
    struct zsock_pollfd fd;                     /**< the socket of the client, or fd -1 when no connection is open */
    uint8_t rx[TPP_ZMQ_BUF];                    /**< the receive buffer of the library */
    uint8_t tx[TPP_ZMQ_BUF];                    /**< the transmit buffer of the library */
    uint8_t payload[TPP_ZMQ_UNIT_MAX];          /**< the payload of the PUBLISH that is being handed over */
    uint8_t topic[TPP_ZMQ_TOPIC_MAX];           /**< its topic name */
    struct mqtt_utf8 client_id_str;             /**< the client identifier that the client points at */
    struct mqtt_utf8 user;                      /**< the user name that the client points at */
    struct mqtt_utf8 pass;                      /**< the password that the client points at */
    tpp_mqtt_event ev;                          /**< the event waiting for next */
    int have_ev;                                /**< ev is set */
    uint16_t next_id;                           /**< the latest packet identifier of a PUBLISH */
    uint16_t sub_id;                            /**< the packet identifier of the next SUBSCRIBE */
};

/** Clears z and fills the table ops of the port with it; z must outlive the driver. @param z the state of the client @param ops receives the table of the port */
void tpp_zmq_ops(struct tpp_zmq *z, tpp_mqtt_ops *ops);

#endif /* TPP_LINK_PLATFORMS_STACKS_MQTT_ZEPHYR_MQTT_ZEPHYR_H_ */
