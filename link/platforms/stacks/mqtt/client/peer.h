// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/platforms/stacks/mqtt/client/peer.h
 * The side of a broker in the codec of the minimal MQTT client, for tests and the fuzz driver only (never linked into a client): it reads what a client writes (CONNECT, SUBSCRIBE,
 * PUBLISH, PUBACK, PINGREQ, DISCONNECT) and writes what a broker sends, so that every packet can be tested both ways. Written from memory of MQTT 5.0 sections 3.1 to 3.15.
 * @ingroup link_stacks */
#ifndef TPP_LINK_PLATFORMS_STACKS_MQTT_CLIENT_PEER_H_
#define TPP_LINK_PLATFORMS_STACKS_MQTT_CLIENT_PEER_H_

#include <stdint.h>

#include "link/platforms/stacks/mqtt/client/packet.h"

#ifdef __cplusplus
extern "C" {
#endif

/** What a broker reads in a CONNECT. */
typedef struct tpp_mqtt_peer_connect {
    const uint8_t *client_id, *user, *password;   /* the client identifier, the user name and the password (NULL when not sent) */
    uint32_t client_id_len, user_len, password_len;  /* their lengths */
    uint32_t flags, keep_alive, receive_max;      /* the connect flags, the keep-alive, the Receive Maximum (0 when not sent) */
    uint64_t props_seen;                          /* a bit for each property identifier that came */
} tpp_mqtt_peer_connect;

/** What a broker reads in a SUBSCRIBE of one filter. */
typedef struct tpp_mqtt_peer_subscribe {
    const uint8_t *filter;                        /* the topic filter */
    uint32_t filter_len, id, options;             /* its length, the packet identifier, the subscription options byte */
} tpp_mqtt_peer_subscribe;

/** The type of a packet: its first byte shifted right by 4 (1 CONNECT, 3 PUBLISH, 4 PUBACK, 8 SUBSCRIBE, 12 PINGREQ, 14 DISCONNECT). */
uint32_t tpp_mqtt_peer_type(const uint8_t *pkt);

/** Reads a CONNECT: OK, or MALFORMED / PROTOCOL (a protocol name or a version that is not MQTT 5, a reserved flag set). */
int32_t tpp_mqtt_peer_dec_connect(const uint8_t *pkt, uint32_t len, tpp_mqtt_peer_connect *out);

/** Reads a SUBSCRIBE of exactly one filter. */
int32_t tpp_mqtt_peer_dec_subscribe(const uint8_t *pkt, uint32_t len, tpp_mqtt_peer_subscribe *out);

/** Reads a PUBLISH, a PUBACK or a DISCONNECT of a client into an event (as tpp_mqtt_decode does for a broker's); PINGREQ gives TPP_MQTT_PONG. */
int32_t tpp_mqtt_peer_dec_other(const uint8_t *pkt, uint32_t len, tpp_mqtt_event *ev);

/** Writes a CONNACK with the reason, Session Present, the properties that c.present says, and extra: more property bytes (id and value), put in as they are. The length, or a negative code. */
int32_t tpp_mqtt_peer_enc_connack(uint8_t *out, uint32_t cap, const tpp_mqtt_connack *c, uint32_t session_present, const uint8_t *extra, uint32_t extra_len);

/** Writes a SUBACK of one reason code. */
int32_t tpp_mqtt_peer_enc_suback(uint8_t *out, uint32_t cap, uint32_t id, uint32_t reason);

/** Writes a PUBACK; the short form for reason 0 when long_form is 0. */
int32_t tpp_mqtt_peer_enc_puback(uint8_t *out, uint32_t cap, uint32_t id, uint32_t reason, int long_form);

/** Writes a PUBLISH of QoS qos (0, 1 or 2) with the property bytes props (as they are, id and value; may be NULL) and the flags dup and retain. */
int32_t tpp_mqtt_peer_enc_publish(uint8_t *out, uint32_t cap, uint32_t qos, uint32_t id, const uint8_t *topic, uint32_t topic_len, const uint8_t *payload, uint32_t payload_len,
                                  const uint8_t *props, uint32_t props_len, uint32_t dup, uint32_t retain);

/** Writes a PINGRESP. */
int32_t tpp_mqtt_peer_enc_pingresp(uint8_t *out, uint32_t cap);

/** Writes a DISCONNECT of a broker: the short form for reason 0, and with a Reason String property when with_string is 1. */
int32_t tpp_mqtt_peer_enc_disconnect(uint8_t *out, uint32_t cap, uint32_t reason, int with_string);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_PLATFORMS_STACKS_MQTT_CLIENT_PEER_H_ */
