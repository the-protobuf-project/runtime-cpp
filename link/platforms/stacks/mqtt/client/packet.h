// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/mqtt/client/packet.h
 * The codec of the minimal MQTT 5 client (docs/mqtt.md section 4): the packets that
 * spec.md 4.7 needs, as bytes, with no socket and no allocation. Encoders write a whole
 * packet to out (cap bytes) and return its length, or a negative code; decode reads one
 * whole packet and fills an event of the port. The fixed header and the properties follow
 * MQTT 5.0 sections 2 and 3, written from memory: the real broker is the check. peer.h
 * has the side of a broker, for tests.
 * @ingroup link_stacks */
#ifndef TPP_LINK_PLATFORMS_STACKS_MQTT_CLIENT_PACKET_H_
#define TPP_LINK_PLATFORMS_STACKS_MQTT_CLIENT_PACKET_H_

#include <stdint.h>

#include "link/platforms/stacks/mqtt/mqtt.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Result: the packet is malformed (a length that does not fit, a cut, a bad flag):
 * reason code 0x81. */
#define TPP_MQTT_E_MALFORMED -30
/** Result: the packet is well formed and not allowed (a type or a property that must not
 * come, a duplicate, a bad value): reason code 0x82. */
#define TPP_MQTT_E_PROTOCOL -31
/** Result of decode: a PINGRESP, which is no event of the port. */
#define TPP_MQTT_PONG 6
/** The longest remaining length of a packet: 4 bytes of length. */
#define TPP_MQTT_MAX_REMAINING 268435455u
/** The size of the largest header of a packet the client writes besides topic, payload
 * and CONNECT strings: 1 + 4 + 2 + 2 + 5. */
#define TPP_MQTT_HEAD_MAX 14u

/** Writes the variable byte integer v (0 to 268435455) to out; its length (1 to 4), or
 * MALFORMED for a v that is too large, or BUFFER_TOO_SMALL. @param out where to write
 * @param cap the bytes at out @param v the value @return the length, or an error code as
 * above */
int32_t tpp_mqtt_put_varint(uint8_t *out, uint32_t cap, uint32_t v);

/** Reads a variable byte integer from n bytes: its length and *v; 0 when the bytes end
 * inside it; MALFORMED for 5 bytes or one that is longer than it needs to be. @param b
 * the bytes @param n the bytes at b @param v receives the value @return the length, 0 or
 * MALFORMED */
int32_t tpp_mqtt_get_varint(const uint8_t *b, uint32_t n, uint32_t *v);

/** Finds the end of the packet that starts at b: 0 when n bytes are not enough to know
 * it, 1 with *total the size of the whole packet, MALFORMED for a bad remaining length.
 * @param b the bytes @param n the bytes at b @param total receives the size of the whole
 * packet @return 1, 0 or MALFORMED */
int32_t tpp_mqtt_frame(const uint8_t *b, uint32_t n, uint32_t *total);

/** CONNECT of 4.7: Clean Start 1, no will, Receive Maximum from p, the user name and
 * password when given. The length, INVALID_ARGUMENT (no client id, a string above 65535),
 * BUFFER_TOO_SMALL. @param out where to write @param cap the bytes at out @param p the
 * fields of the CONNECT @return the length, or an error code as above */
int32_t tpp_mqtt_enc_connect(uint8_t *out, uint32_t cap, const tpp_mqtt_params *p);

/** SUBSCRIBE of one filter: QoS 1, No Local 1, Retain As Published 0, Retain Handling 2,
 * no properties. @param out where to write @param cap the bytes at out @param id the
 * packet identifier (1 to 65535) @param filter the topic filter @param len the bytes at
 * filter (1 to 65535) @return the length, INVALID_ARGUMENT or BUFFER_TOO_SMALL */
int32_t tpp_mqtt_enc_subscribe(uint8_t *out, uint32_t cap, uint32_t id,
                               const uint8_t *filter, uint32_t len);

/** PUBLISH of QoS 1, DUP 0, RETAIN 0, no properties, with the packet identifier id (1 to
 * 65535). @param out where to write @param cap the bytes at out @param id the packet
 * identifier @param topic the topic name @param topic_len the bytes at topic (1 to 65535)
 * @param payload the payload, or NULL when empty @param payload_len the bytes at payload
 * @return the length, INVALID_ARGUMENT, TOO_LARGE or BUFFER_TOO_SMALL */
int32_t tpp_mqtt_enc_publish(uint8_t *out, uint32_t cap, uint32_t id,
                             const uint8_t *topic, uint32_t topic_len,
                             const uint8_t *payload, uint32_t payload_len);

/** PUBACK with the identifier id; the short form (no reason code) for reason 0.
 * @param out where to write @param cap the bytes at out @param id the packet identifier
 * (1 to 65535) @param reason the reason code (0 to 255) @return the length,
 * INVALID_ARGUMENT or BUFFER_TOO_SMALL */
int32_t tpp_mqtt_enc_puback(uint8_t *out, uint32_t cap, uint32_t id, uint32_t reason);

/** PINGREQ. @param out where to write @param cap the bytes at out @return the length, or
 * BUFFER_TOO_SMALL */
int32_t tpp_mqtt_enc_pingreq(uint8_t *out, uint32_t cap);

/** DISCONNECT with a reason code (the short form for 0). @param out where to write
 * @param cap the bytes at out @param reason the reason code (0 to 255) @return the
 * length, INVALID_ARGUMENT or BUFFER_TOO_SMALL */
int32_t tpp_mqtt_enc_disconnect(uint8_t *out, uint32_t cap, uint32_t reason);

/**
 * Reads one whole packet that a broker sends (len bytes, as tpp_mqtt_frame found them):
 * CONNACK, SUBACK, PUBLISH (QoS 0 or 1), PUBACK and DISCONNECT fill *ev (kind CONNACK,
 * SUBACK, MESSAGE, PUBACK, LOST) and return its kind; a PINGRESP returns TPP_MQTT_PONG.
 * MALFORMED or PROTOCOL for anything else: a QoS 2 PUBLISH, a Topic Alias, a property
 * twice, an empty topic. The pointers of a MESSAGE point into pkt.
 * @param pkt the packet @param len the bytes at pkt @param ev receives the event @return
 * the kind of the event, TPP_MQTT_PONG, MALFORMED or PROTOCOL
 */
int32_t tpp_mqtt_decode(const uint8_t *pkt, uint32_t len, tpp_mqtt_event *ev);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_PLATFORMS_STACKS_MQTT_CLIENT_PACKET_H_ */
