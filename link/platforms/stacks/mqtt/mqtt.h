// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/platforms/stacks/mqtt/mqtt.h
 * The MQTT client port (api.md section 7.3; spec.md section 4.7 of the link repository; docs/mqtt.md): the one small interface between the MQTT driver and a client of MQTT 5.0.
 * It is a table of functions that the application gives to the driver, so that it can wire the client it has: stacks/mqtt/client is a minimal client of our own over the sockets
 * port, stacks/mqtt/esp-idf and stacks/mqtt/zephyr are source only (NOT RUN). The calls never block (wait aside), never call into Link and keep no global. Results are
 * TPP_LINK_OK or a negative TPP_LINK_E_*. What 4.7 fixes is not a parameter: Clean Start 1, no Session Expiry Interval, no will, Topic Alias Maximum 0, QoS 1, RETAIN 0, no
 * properties in a PUBLISH, subscriptions with No Local 1, Retain As Published 0 and Retain Handling 2 and no identifier, no outbox, no offline queue.
 * @ingroup link_stacks */
#ifndef TPP_LINK_PLATFORMS_STACKS_MQTT_MQTT_H_
#define TPP_LINK_PLATFORMS_STACKS_MQTT_MQTT_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Event: the CONNACK came (event.connack). */
#define TPP_MQTT_EV_CONNACK 1
/** Event: the SUBACK of the oldest SUBSCRIBE that was not answered came (event.reason). */
#define TPP_MQTT_EV_SUBACK 2
/** Event: the PUBACK of a PUBLISH came (event.id, event.reason). */
#define TPP_MQTT_EV_PUBACK 3
/** Event: a PUBLISH came (topic, payload; event.id is its packet identifier, 0 for QoS 0, and the unit must be acknowledged with ack when it is not 0). */
#define TPP_MQTT_EV_MESSAGE 4
/** Event: the connection is over (event.reason): the code of the DISCONNECT of the broker, or of the one the port sent for a fault, or 0 for a closed or reset connection. */
#define TPP_MQTT_EV_LOST 5

/** CONNACK property present: Receive Maximum. */
#define TPP_MQTT_HAS_RECEIVE_MAX 0x01u
/** CONNACK property present: Maximum Packet Size. */
#define TPP_MQTT_HAS_MAX_PACKET 0x02u
/** CONNACK property present: Maximum QoS (0 or 1). */
#define TPP_MQTT_HAS_MAX_QOS 0x04u
/** CONNACK property present: Wildcard Subscription Available. */
#define TPP_MQTT_HAS_WILDCARD 0x08u
/** CONNACK property present: Server Keep Alive. */
#define TPP_MQTT_HAS_KEEP_ALIVE 0x10u
/** CONNACK property present: Topic Alias Maximum. */
#define TPP_MQTT_HAS_ALIAS_MAX 0x20u

/** The CONNACK as the binding reads it: the reason code and the properties of 4.7 that are present (a bit of present for each). */
typedef struct tpp_mqtt_connack {
    uint32_t reason;                          ///< the reason code (0 is success)
    uint32_t present;                         ///< TPP_MQTT_HAS_* of the values below that are in the packet
    uint32_t receive_max;                     ///< Receive Maximum (a value of 0 is kept: the binding refuses it)
    uint32_t max_packet;                      ///< Maximum Packet Size
    uint32_t max_qos;                         ///< Maximum QoS
    uint32_t wildcard;                        ///< Wildcard Subscription Available
    uint32_t keep_alive;                      ///< Server Keep Alive in seconds
    uint32_t alias_max;                       ///< Topic Alias Maximum
} tpp_mqtt_connack;

/** One event of the port, in the order in which it happened. The pointers of a MESSAGE are valid until the next call of the port. */
typedef struct tpp_mqtt_event {
    uint32_t kind;                            ///< TPP_MQTT_EV_*
    uint32_t reason;                          ///< a reason code
    uint32_t id;                              ///< a packet identifier
    uint32_t topic_len;                       ///< the bytes at topic of a MESSAGE
    uint32_t payload_len;                     ///< the bytes at payload of a MESSAGE
    const uint8_t *topic;                     ///< the topic name of a MESSAGE
    const uint8_t *payload;                   ///< the payload of a MESSAGE
    tpp_mqtt_connack connack;                 ///< the CONNACK of a CONNACK
} tpp_mqtt_event;

/** What connect needs: the fields of the CONNECT of 4.7 that the application chooses. */
typedef struct tpp_mqtt_params {
    uint32_t struct_size;                     ///< sizeof this struct
    uint32_t abi_version;                     ///< TPP_LINK_ABI_VERSION
    const char *broker;                       ///< where to connect, in the words of the port ("a.b.c.d:port" for the minimal client)
    const char *client_id;                    ///< the client identifier (not empty)
    const char *user;                         ///< the user name, or NULL
    const uint8_t *password;                  ///< the password, or NULL (it is sent, never kept)
    uint32_t password_len;                    ///< the length of the password
    uint32_t keep_alive_s;                    ///< the keep-alive in seconds (0: none)
    uint32_t receive_max;                     ///< the Receive Maximum to send: 1 to 64
} tpp_mqtt_params;

/** The table of one client. user is its state; every function gets it first. A table that the application writes sets struct_size and abi_version first. */
typedef struct tpp_mqtt_ops {
    uint32_t struct_size;                     ///< sizeof this struct
    uint32_t abi_version;                     ///< TPP_LINK_ABI_VERSION
    void *user;                               ///< the state of the client, passed to every function
    /** Starts a connection with the CONNECT of 4.7 and the fields of p; what follows comes as events. OK, INVALID_ARGUMENT, BAD_STATE (one is open), IO. */
    int32_t (*connect)(void *user, const tpp_mqtt_params *p);
    /** Sends a SUBSCRIBE for one filter (QoS 1, No Local 1, Retain As Published 0, Retain Handling 2); its SUBACK is one event, in the order of the calls. OK, WOULD_BLOCK, BAD_STATE. */
    int32_t (*subscribe)(void *user, const uint8_t *filter, uint32_t len);
    /** Sends a PUBLISH of QoS 1 with no properties and RETAIN 0; *id is its packet identifier, which the PUBACK event carries. OK, WOULD_BLOCK (a packet is still being written), BAD_STATE, TOO_LARGE. */
    int32_t (*publish)(void *user, const uint8_t *topic, uint32_t topic_len, const uint8_t *payload, uint32_t payload_len, uint32_t *id);
    /** Sends the PUBACK of a message, reason code 0. Called in the order in which the MESSAGEs came, once for each message with a non-zero id. OK, WOULD_BLOCK (try again), BAD_STATE. */
    int32_t (*ack)(void *user, uint32_t id);
    /** Takes the next event: 1 filled, 0 none now, below 0 an error. Does the work of the port: reads, writes what is pending, the keep-alive. */
    int32_t (*next)(void *user, tpp_mqtt_event *event);
    /** Sleeps until an event may be there, the port has something to do, or until_ms of now_ms (UINT64_MAX: for ever); OK, also when it returns early. */
    int32_t (*wait)(void *user, uint64_t until_ms);
    /** Ends a wait that sleeps, or the next one, from outside; UNSUPPORTED when the port has no signal. */
    int32_t (*wake)(void *user);
    /** Sends a DISCONNECT with the reason code and closes the connection; no LOST event follows. */
    void (*disconnect)(void *user, uint32_t reason);
    /** Closes the connection with no DISCONNECT; harmless when none is open and twice. No LOST event follows. */
    void (*close)(void *user);
    /** The clock of the port in milliseconds: the system's, or a virtual time. */
    uint64_t (*now_ms)(void *user);
} tpp_mqtt_ops;

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_PLATFORMS_STACKS_MQTT_MQTT_H_ */
