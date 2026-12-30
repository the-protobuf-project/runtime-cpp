// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/platforms/stacks/mqtt/client/wire.h
 * Internal to the codec of the minimal MQTT client: a cursor over the bytes of one packet, and the walk of a properties block. Not a public interface.
 * @ingroup link_stacks */
#ifndef TPP_LINK_PLATFORMS_STACKS_MQTT_CLIENT_WIRE_H_
#define TPP_LINK_PLATFORMS_STACKS_MQTT_CLIENT_WIRE_H_

#include <stdint.h>

#include "link/platforms/stacks/mqtt/client/packet.h"

#ifdef __cplusplus
extern "C" {
#endif

/** A cursor: the bytes that are left. */
typedef struct tpp_mqtt_rd {
    const uint8_t *p;   ///< the next byte
    uint32_t n;         ///< the bytes left
} tpp_mqtt_rd;

/** The values of the properties that the binding reads, and the set of the identifiers that were present (bit id, ids up to 0x2A). */
typedef struct tpp_mqtt_props {
    uint64_t seen;                    ///< a bit for each identifier that came
    uint32_t receive_max;             ///< Receive Maximum
    uint32_t max_packet;              ///< Maximum Packet Size
    uint32_t keep_alive;              ///< Server Keep Alive
    uint32_t alias_max;               ///< Topic Alias Maximum
    uint32_t max_qos;                 ///< Maximum QoS
    uint32_t wildcard;                ///< Wildcard Subscription Available
} tpp_mqtt_props;

/** Takes n bytes from r: a pointer to them, or NULL (r is left as it was) when fewer are left. @param r the cursor @param n the bytes to take @return the bytes, or NULL */
const uint8_t *tpp_mqtt_rd_take(tpp_mqtt_rd *r, uint32_t n);

/** Takes a 16-bit value; 0 on success, MALFORMED when fewer than 2 bytes are left. @param r the cursor @param v receives the value @return 0 or MALFORMED */
int32_t tpp_mqtt_rd_u16(tpp_mqtt_rd *r, uint32_t *v);

/** Takes a string or binary data with a 16-bit length: *s and *n; MALFORMED when it does not fit. @param r the cursor @param s receives the bytes @param n receives their length @return 0 or MALFORMED */
int32_t tpp_mqtt_rd_str(tpp_mqtt_rd *r, const uint8_t **s, uint32_t *n);

/** Writes the fixed header of a packet whose first byte is type_flags and whose rest is body bytes, and checks that cap holds all of it: the size of the header, or a negative code. @param out where to write @param cap the bytes at out @param type_flags the first byte @param body the bytes of the rest of the packet @return the size of the header, MALFORMED or BUFFER_TOO_SMALL */
int32_t tpp_mqtt_head(uint8_t *out, uint32_t cap, uint8_t type_flags, uint32_t body);

/** Writes a 16-bit value, big endian, and returns the next place. @param o where to write @param v the value @return the next place */
uint8_t *tpp_mqtt_put16(uint8_t *o, uint32_t v);

/** Writes a string or binary data with its 16-bit length and returns the next place. @param o where to write @param s the bytes @param n their length @return the next place */
uint8_t *tpp_mqtt_put_str(uint8_t *o, const uint8_t *s, uint32_t n);

/** Reads the properties block that starts at r (its length, then the properties) into out: every property by its type, a duplicate of a single-use one is PROTOCOL, an unknown one MALFORMED. @param r the cursor, at the length of the block @param out receives the values and the identifiers seen @return 0, MALFORMED or PROTOCOL */
int32_t tpp_mqtt_rd_props(tpp_mqtt_rd *r, tpp_mqtt_props *out);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_PLATFORMS_STACKS_MQTT_CLIENT_WIRE_H_ */
