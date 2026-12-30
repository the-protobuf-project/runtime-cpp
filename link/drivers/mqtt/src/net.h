// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/mqtt/src/net.h
 * Internal to the MQTT driver: the states of the connection to the broker and the
 * functions that net.c, net_links.c, route.c, link.c and connect.c share. Not a public
 * interface.
 * @ingroup link_mqtt */
#ifndef TPP_LINK_DRIVERS_MQTT_NET_H_
#define TPP_LINK_DRIVERS_MQTT_NET_H_

#include <stdint.h>

#include "link/drivers/mqtt/mqtt.h"

#ifdef __cplusplus
extern "C" {
#endif

/** State: no connection and none being made; the next pass connects. */
#define TPP_MQTT_NET_IDLE 0u
/** State: connect was called; the CONNACK is awaited. */
#define TPP_MQTT_NET_CONNECTING 1u
/** State: the CONNACK was a success; the SUBACKs are awaited. */
#define TPP_MQTT_NET_SUBSCRIBING 2u
/** State: transport up: every SUBACK was a success. */
#define TPP_MQTT_NET_UP 3u
/** State: waiting for the time of the next attempt. */
#define TPP_MQTT_NET_WAIT 4u
/** State: ended for good (a takeover, a refusal of the wildcard, the host stopped, or a
 * borrowed client that was lost). */
#define TPP_MQTT_NET_STOPPED 5u

/** Checks the options and fills net: for a device (device_id not NULL, which is also the
 * default client identifier) with its table of one link, else for a host. Connect
 * (options->connack NULL) waits for the first pass. INVALID_ARGUMENT, BUFFER_TOO_SMALL.
 * @param net the connection @param o the options @param device_id the device's id, or
 * NULL for a host @return TPP_LINK_OK, or an error code as above */
int32_t tpp_link_mqtt_net_init(tpp_link_mqtt_net *net, const tpp_link_mqtt_options *o,
                               const char *device_id);

/** The wait of the net: until until_ms, or the time of the next attempt, or at once when
 * an attempt is due or tpp_link_mqtt_pending is true; the code of the port. @param net
 * the connection @param until_ms the latest time to return, in ms @return the code of the
 * port */
int32_t tpp_link_mqtt_net_wait(tpp_link_mqtt_net *net, uint64_t until_ms);

/** Sends the SUBSCRIBEs that are not sent: a device's to-device topic, a listed device's
 * from-device topic for each device of a host's list, or the wildcard. OK (also when the
 * port said WOULD_BLOCK), or the port's error. @param net the connection @return
 * TPP_LINK_OK, or the port's error */
int32_t tpp_link_mqtt_subscribe_all(tpp_link_mqtt_net *net);

/** Use: takes the CONNACK that the caller got as the connection's own (the same checks),
 * and goes on to the subscriptions. @param net the connection @param connack the CONNACK
 * that the caller got */
void tpp_link_mqtt_net_borrowed(tpp_link_mqtt_net *net, const tpp_mqtt_connack *connack);

/** Does what is due on the connection: the attempt whose time has come, the events of the
 * port, the SUBSCRIBEs, the PUBACKs of units that were handed over. @param net the
 * connection */
void tpp_link_mqtt_net_pass(tpp_link_mqtt_net *net);

/** The links of the net lose the connection: a DOWN for each that was up, the held unit
 * marked stale, the ring emptied. @param net the connection */
void tpp_link_mqtt_net_down(tpp_link_mqtt_net *net);

/** Gives a link its unit size for the connection that is up and the UP event; 0, or
 * TPP_LINK_MQTT_E_DOWN when the unit size is below 20 (the link is not up). @param net
 * the connection @param link the link @return 0, or TPP_LINK_MQTT_E_DOWN */
int32_t tpp_link_mqtt_net_link_up(tpp_link_mqtt_net *net, tpp_link_mqtt_link *link);

/** A message of the port: parse, find the link, keep it in the ring or ignore it (and
 * count it). Returns 0, or a reason code when the connection must end with it. @param net
 * the connection @param ev the message @return 0, or the reason code */
uint32_t tpp_link_mqtt_route(tpp_link_mqtt_net *net, const tpp_mqtt_event *ev);

/** True while the driver holds what only the application's next step takes: a unit that
 * waits in the ring, or an UP or a DOWN to report (api.md section 7.1: a wait must not
 * sleep then). @param net the connection @return non-zero while such a thing is held,
 * else 0 */
int tpp_link_mqtt_pending(const tpp_link_mqtt_net *net);

/** Hands the oldest unit of link out of the ring into buf; *len is 0 when there is none;
 * BUFFER_TOO_SMALL. The unit's PUBACK is sent when it and every older unit were handed
 * out. @param net the connection @param link the link @param buf receives the unit
 * @param cap its bytes @param len receives the unit's length, 0 for none @return
 * TPP_LINK_OK, or BUFFER_TOO_SMALL */
int32_t tpp_link_mqtt_take(tpp_link_mqtt_net *net, tpp_link_mqtt_link *link, uint8_t *buf,
                           uint32_t cap, uint32_t *len);

/** Sends the PUBACKs of the units at the front of the ring that were handed out, in the
 * order in which they came. @param net the connection */
void tpp_link_mqtt_ack_advance(tpp_link_mqtt_net *net);

/** Drops the units of link that wait in the ring (they count as handed out). @param net
 * the connection @param link the link */
void tpp_link_mqtt_discard(tpp_link_mqtt_net *net, const tpp_link_mqtt_link *link);

/** Makes the link of device_id (checks it against the list of a host and the prefix) and
 * puts it in the table of net. INVALID_ARGUMENT, BAD_STATE (it has one), WOULD_BLOCK (the
 * table is full). @param net the connection @param link the link @param device_id the
 * device's id @return TPP_LINK_OK, or an error code as above */
int32_t tpp_link_mqtt_attach(tpp_link_mqtt_net *net, tpp_link_mqtt_link *link,
                             const char *device_id);

/** Takes the link out of the table of net (its units are dropped). @param net the
 * connection @param link the link */
void tpp_link_mqtt_detach(tpp_link_mqtt_net *net, tpp_link_mqtt_link *link);

/** The hooks of a conn over a link of this driver. */
extern const tpp_link_conn_hooks tpp_link_mqtt_hooks;

/** The transport operations of a link: send and receive. @param link the link @param ops
 * receives the operations */
void tpp_link_mqtt_ops(tpp_link_mqtt_link *link, tpp_link_transport_ops *ops);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_DRIVERS_MQTT_NET_H_ */
