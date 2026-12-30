// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/drivers/mqtt/mqtt.h
 * The MQTT 5 driver (spec.md section 4.7 of the link repository, api.md section 7.3, docs/mqtt.md): the device end, and the host end with one link for each device, over an MQTT
 * client port (link/platforms/stacks/mqtt/mqtt.h). A device is one link on one connection to the broker; a host is one connection and a link for each device it serves. Connect dials
 * and owns the connection, Use borrows a client that the caller connected. The unit is one packet in one PUBLISH of QoS 1; the facts are BOUNDARIES, INTEGRITY and ORDERED, not RELIABLE.
 * Not run on a board: only on a computer, against a broker on 127.0.0.1. Every conn of one net is stepped by one task; the caller gives all the storage (no allocation).
 * @ingroup link_mqtt */
#ifndef TPP_LINK_DRIVERS_MQTT_MQTT_H_
#define TPP_LINK_DRIVERS_MQTT_MQTT_H_

#include <stdint.h>

#include "link/drivers/conn/conn.h"
#include "link/drivers/mqtt/src/rules.h"
#include "link/platforms/stacks/mqtt/mqtt.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The default unit size C: a message of the default max_message of 1024 and its largest header (1041) is not fragmented. */
#define TPP_LINK_MQTT_DEFAULT_UNIT 1100u
/** The bytes of one entry of the hand-over ring for a unit size C: a header and the unit, aligned to 8. */
#define TPP_LINK_MQTT_SLOT(c) (16u + (((c) + 7u) & ~7u))
/** The bytes of ring for rx_slots entries of unit size C. */
#define TPP_LINK_MQTT_RING(c, slots) ((slots) * TPP_LINK_MQTT_SLOT(c))

/** What the application can read of a connection (api.md 7.3: the binding reports the reason codes and counts what it ignored). All counters start at 0. */
typedef struct tpp_link_mqtt_stats {
    /** @{ */ uint32_t connects, downs; /**< connections that reached transport up; connections that ended */                               /** @} */
    /** @{ */ uint32_t last_connack, last_suback; /**< the reason code of the last CONNACK and of the last SUBACK that was not a success */ /** @} */
    /** @{ */ uint32_t last_lost, stopped;
    /**< the reason code of the last LOST; the reason that ended the net for good (0x8E takeover, 0xA2 no wildcard), else 0 */ /** @} */
    /** @{ */ uint32_t puback_failed, last_puback; /**< PUBACKs with a reason code of 0x80 or more, and the last such code */  /** @} */
    /** @{ */ uint32_t ignored, discarded;
    /**< units received for no link, of no topic of the binding or too large; units that were not sent for a connection that ended */ /** @} */
    uint32_t unit_down; /**< connections whose unit size was below 20 */
} tpp_link_mqtt_stats;

/** The connection to the broker: caller storage, zeroed before the factory; the fields are the driver's. */
typedef struct tpp_link_mqtt_net {
    const tpp_mqtt_ops *port;          /**< the client */
    struct tpp_link_mqtt_link **links; /**< the links on this connection, max_links places */
    struct tpp_link_mqtt_link *one;    /**< a device end: the only place of links */
    /** @{ */ const char *broker, *client_id, *user; /**< where, who, and the user name (Connect only for the first) */ /** @} */
    const uint8_t *password;                                            /**< the password (passed to the port, never copied) */
    const char *const *devices;                                         /**< a host's list of devices, or NULL */
    int32_t (*on_unknown)(void *user, const uint8_t *id, uint32_t len); /**< a host's callback for a unit from a device without a link */
    void *on_unknown_user;                                              /**< passed to on_unknown */
    uint8_t *ring;                                                      /**< the hand-over ring: slots entries of TPP_LINK_MQTT_SLOT(unit) bytes */
    tpp_link_mqtt_stats stats;                                          /**< what the application can read */
    uint64_t retry_at_ms;                                               /**< when the next attempt may start (state WAIT) */
    /** @{ */ uint32_t password_len, keep_alive_s, unit, inflight_cfg; /**< its length; the keep-alive asked; C; the in-flight limit asked */      /** @} */
    /** @{ */ uint32_t wait_min, wait_max, wait_ms, slots; /**< the reconnection waits and the wait now; entries in the ring */                    /** @} */
    /** @{ */ uint32_t head, count, n_limit, n_out; /**< the ring: the oldest entry, the entries; N; the PUBLISH packets that wait for a PUBACK */ /** @} */
    /** @{ */ uint32_t max_links, n_links, n_devices, subs_sent, subs_acked;
    /**< the table of links; its use; the list; the SUBSCRIBEs sent and answered */                                   /** @} */
    /** @{ */ uint32_t max_packet, has_max_packet; /**< the Maximum Packet Size of the CONNACK and whether it came */ /** @} */
    uint32_t prefix_len;                                                                                              /**< the length of prefix */
    uint8_t prefix[TPP_LINK_MQTT_PREFIX_MAX + 1u];                                                                    /**< the prefix of the topics */
    /** @{ */ uint8_t state, device, owned, no_list; /**< IDLE .. STOPPED; a device end; Connect (not Use); a host with no list (the wildcard) */ /** @} */
    uint8_t pad_[4]; /**< keeps the alignment */
} tpp_link_mqtt_net;

/** One link of a device or of a host: caller storage, zeroed before the factory. */
typedef struct tpp_link_mqtt_link {
    tpp_link_mqtt_net *net;                                                                                               /**< its connection */
    /** @{ */ uint32_t unit, topic_len; /**< the unit size of the connection now (0 while not up); the length of topic */ /** @} */
    uint32_t id_len;                                                                                                      /**< the length of the device_id */
    uint8_t id[TPP_LINK_MQTT_DEVICE_MAX];                                                                                 /**< the device_id */
    uint8_t topic[TPP_LINK_MQTT_TOPIC_MAX]; /**< the topic name of its PUBLISH: from-device for a device, to-device for a host */
    /** @{ */ uint8_t up, up_event, down_event, refused;
    /**< the transport is up; an UP to report; a DOWN to report; the last send was refused (the pump holds a unit) */ /** @} */
    /** @{ */ uint8_t stale, pad_[3]; /**< the held unit belongs to a connection that ended; keeps the alignment */   /** @} */
} tpp_link_mqtt_link;

/** The options of the factories. Zero is not valid: the port, the net and the ring are required. */
typedef struct tpp_link_mqtt_options {
    /** @{ */ uint32_t struct_size, abi_version; /**< sizeof and TPP_LINK_ABI_VERSION */ /** @} */
    const tpp_mqtt_ops *port;                                                            /**< the client; it outlives the net */
    tpp_link_mqtt_net *net;                                                              /**< the storage of the connection (zeroed) */
    const char *broker;                                                                  /**< Connect: where the port connects (the words of the port) */
    /// the MQTT client identifier: a device's default is its device_id; a host must give one, unique among its connections
    const char *client_id;
    const char *user;        /**< the user name, or NULL */
    const uint8_t *password; /**< the password, or NULL */
    const char *prefix;      /**< the first levels of the topics; NULL is "tpp/link" */
    uint8_t *ring;           /**< memory of TPP_LINK_MQTT_RING(unit, rx_slots) bytes, aligned to 8 */
    /** @{ */ uint32_t ring_len, password_len; /**< its size; the length of the password */ /** @} */
    /** @{ */ uint32_t unit, inflight, rx_slots;
    /**< C (0: 1100; below 20 is INVALID_ARGUMENT); N asked (0: 16; at most 64); entries of the ring (0: 4; at most 64) */ /** @} */
    uint32_t keep_alive_s; /**< the keep-alive in seconds (0: 60) */
    /** @{ */ uint32_t reconnect_min_ms, reconnect_max_ms; /**< the wait between attempts: the shortest (0: 1000) and the longest (0: 60000) */ /** @} */
    const tpp_mqtt_connack *connack;                                                 /**< Use: the CONNACK that the caller got; Connect: NULL */
    tpp_link_mqtt_link **links;                                                      /**< a host: the table of its links, max_links places */
    /** @{ */ uint32_t max_links, n_devices; /**< its size; the length of devices */ /** @} */
    /// a host: the devices it serves (one subscription for each), or NULL: the wildcard and links started from what it hears
    const char *const *devices;
    /// a host without a list: a unit came from this device, which has no link; start one, or not (the unit is then ignored)
    int32_t (*on_unknown)(void *user, const uint8_t *id, uint32_t len);
    void *on_unknown_user; /**< passed to on_unknown */
} tpp_link_mqtt_options;

/** A device end: connects to the broker, subscribes to its to-device topic and makes the link. Errors as tpp_link_conn_begin, plus INVALID_ARGUMENT (the device_id, the prefix, a unit size below 20). @param conn receives the connection @param link the state of the link to the broker @param device_id the id of this device @param options the options @param config the configuration @param memory the caller memory, tpp_link_conn_memory_size bytes @param memory_len the bytes at memory @return a device end */
int32_t tpp_link_mqtt_device_connect(tpp_link_conn *conn, tpp_link_mqtt_link *link, const char *device_id, const tpp_link_mqtt_options *options,
                                     const tpp_link_config *config, void *memory, uint32_t memory_len);

/** A device end over a client that the caller connected (options->connack is its CONNACK); the conn never connects again and never closes the client. @param conn receives the connection @param link the state of the link to the broker @param device_id the id of this device @param options the options @param config the configuration @param memory the caller memory, tpp_link_conn_memory_size bytes @param memory_len the bytes at memory @return a device end over a client that the caller connected (options->connack is its CONNACK) */
int32_t tpp_link_mqtt_device_use(tpp_link_conn *conn, tpp_link_mqtt_link *link, const char *device_id, const tpp_link_mqtt_options *options,
                                 const tpp_link_config *config, void *memory, uint32_t memory_len);

/** The part of a device end that binds the transport in a conn that tpp_link_conn_begin made (C++ factories): the same checks and the same codes as device_connect and device_use (by options->connack), and the conn is left as it was on a failure. @param conn the conn that tpp_link_conn_begin made @param link the state of the link @param device_id the id of this device @param options the options @return the part of a device end that binds the transport in a conn that tpp_link_conn_begin made (C++ factories) */
int32_t tpp_link_mqtt_device_attach(tpp_link_conn *conn, tpp_link_mqtt_link *link, const char *device_id, const tpp_link_mqtt_options *options);

/** The part of a host link that binds the transport in a conn that tpp_link_conn_begin made: the codes of host_link. @param conn the conn that tpp_link_conn_begin made @param link the state of the link @param net the connection of the host @param device_id the id of the device @return the part of a host link that binds the transport in a conn that tpp_link_conn_begin made */
int32_t tpp_link_mqtt_host_attach(tpp_link_conn *conn, tpp_link_mqtt_link *link, tpp_link_mqtt_net *net, const char *device_id);

/** Starts the connection of a host (options->net). With options->devices it subscribes to each device's from-device topic, without it to the wildcard. INVALID_ARGUMENT, UNSUPPORTED. @param options the options, with the net @return TPP_LINK_OK, or an error code as above */
int32_t tpp_link_mqtt_host_start(const tpp_link_mqtt_options *options);

/** The link of a host to one device (in its list when it has one); closing the conn ends this link and keeps the connection. INVALID_ARGUMENT, WOULD_BLOCK (the table is full), BAD_STATE (the device has a link). @param conn receives the connection @param link the state of the link @param net the connection of the host @param device_id the id of the device @param config the configuration @param memory the caller memory, tpp_link_conn_memory_size bytes @param memory_len the bytes at memory @return the link of a host to one device (in its list when it has one) */
int32_t tpp_link_mqtt_host_link(tpp_link_conn *conn, tpp_link_mqtt_link *link, tpp_link_mqtt_net *net, const char *device_id, const tpp_link_config *config,
                                void *memory, uint32_t memory_len);

/** One pass of the host's connection (the attempts, the events, the PUBACKs): the loop of a host calls it when the host has no link yet (a host without a list waits for the first unit of a device, which only this pass reads); the links pass it too, so it is harmless with them. @param net the connection of the host */
void tpp_link_mqtt_host_pump(tpp_link_mqtt_net *net);

/** Sleeps until the port may have an event, the time of the next attempt, or until_ms (UINT64_MAX: for ever), as the wait of a conn does, for a host with no link; the code of the port. @param net the connection of the host @param until_ms the time to wake at the latest, in ms @return TPP_LINK_OK, or an error code as above */
int32_t tpp_link_mqtt_host_wait(tpp_link_mqtt_net *net, uint64_t until_ms);

/** Ends the connection of a host with a DISCONNECT of reason 0; its links go down and stay down. @param net the connection of the host */
void tpp_link_mqtt_host_stop(tpp_link_mqtt_net *net);

/** The counters of the connection of a conn made by this driver; NULL for another conn. @param conn the connection @return the counters, or NULL for a conn of another driver */
const tpp_link_mqtt_stats *tpp_link_mqtt_stats_of(const tpp_link_conn *conn);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_DRIVERS_MQTT_MQTT_H_ */
