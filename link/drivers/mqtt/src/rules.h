// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/mqtt/src/rules.h
 * The pure rules of the MQTT 5 binding (spec.md section 4.7 of the link repository): the
 * topic name of a PUBLISH, the parse of a received topic name, the unit size U and the
 * in-flight limit N. No state, no port, no allocation; the 117 cases of
 * vectors/pending/mqtt.linkvec run against these functions (vec_run). Results are
 * TPP_LINK_OK or a negative code.
 * @ingroup link_mqtt */
#ifndef TPP_LINK_DRIVERS_MQTT_RULES_H_
#define TPP_LINK_DRIVERS_MQTT_RULES_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** The direction of a topic: the unit goes from the device to the host. */
#define TPP_LINK_MQTT_FROM_DEVICE 0u
/** The direction of a topic: the unit goes from the host to the device. */
#define TPP_LINK_MQTT_TO_DEVICE 1u
/** The longest device_id in bytes. */
#define TPP_LINK_MQTT_DEVICE_MAX 64u
/** The longest prefix in bytes. */
#define TPP_LINK_MQTT_PREFIX_MAX 128u
/** The longest topic name of this binding in bytes: 128 + 1 + 64 + 1 + 11. */
#define TPP_LINK_MQTT_TOPIC_MAX 205u
/** The prefix of the specification, used when the application gives none. */
#define TPP_LINK_MQTT_DEFAULT_PREFIX "tpp/link"
/** The smallest unit size: the smallest packet of section 3. */
#define TPP_LINK_MQTT_MIN_UNIT 20u
/** The most unacknowledged PUBLISH packets in each direction. */
#define TPP_LINK_MQTT_MAX_INFLIGHT 64u
/** Result of the unit size: U is below 20, so the binding does not report transport up.
 */
#define TPP_LINK_MQTT_E_DOWN -20
/** Result of the in-flight limit: a Receive Maximum of 0 is a protocol error of the
 * broker (DISCONNECT 0x82, no transport up). */
#define TPP_LINK_MQTT_E_PROTOCOL -21

/** OK when n bytes at d are a device_id: 1 to 64 bytes of A-Z, a-z, 0-9, dot, underscore
 * and hyphen; else INVALID_ARGUMENT. @param d the bytes @param n their count @return
 * TPP_LINK_OK, or INVALID_ARGUMENT */
int32_t tpp_link_mqtt_check_device(const uint8_t *d, uint32_t n);

/** OK when n bytes at p are a prefix: one or more levels of the same characters, no empty
 * level, at most 128 bytes; else INVALID_ARGUMENT. @param p the bytes @param n their
 * count @return TPP_LINK_OK, or INVALID_ARGUMENT */
int32_t tpp_link_mqtt_check_prefix(const uint8_t *p, uint32_t n);

/** Writes the topic name prefix/device/direction to out (cap bytes), its length to *len;
 * INVALID_ARGUMENT for a prefix or a device_id that breaks its rules or a direction that
 * is not one, BUFFER_TOO_SMALL for cap. @param prefix the prefix @param plen its bytes
 * @param dev the device_id @param dlen its bytes @param dir the direction
 * (TPP_LINK_MQTT_FROM_DEVICE or TPP_LINK_MQTT_TO_DEVICE) @param out receives the topic
 * name @param cap its bytes @param len receives the name's length @return TPP_LINK_OK, or
 * an error code as above */
int32_t tpp_link_mqtt_topic(const uint8_t *prefix, uint32_t plen, const uint8_t *dev,
                            uint32_t dlen, uint32_t dir, uint8_t *out, uint32_t cap,
                            uint32_t *len);

/** The device_id of a received topic name: its offset and length in topic.
 * INVALID_ARGUMENT for any name that is not prefix/device_id/direction with a valid
 * device_id (prefix is valid). @param prefix the prefix @param plen its bytes
 * @param topic the topic name @param tlen its bytes @param dir the direction
 * @param dev_off receives the offset of the device_id @param dev_len receives its length
 * @return TPP_LINK_OK, or INVALID_ARGUMENT */
int32_t tpp_link_mqtt_parse_topic(const uint8_t *prefix, uint32_t plen,
                                  const uint8_t *topic, uint32_t tlen, uint32_t dir,
                                  uint32_t *dev_off, uint32_t *dev_len);

/**
 * The unit size U of 4.7: the largest payload, not above min(65535, c), whose PUBLISH
 * packet (topic_len bytes of topic name, props bytes of properties with their length
 * byte, QoS 1) is not above p, the Maximum Packet Size of the CONNACK (has_p 0: none).
 * INVALID_ARGUMENT when c is below 20, TPP_LINK_MQTT_E_DOWN when U is below 20.
 * @param c the unit size stated @param has_p non-zero when the CONNACK has a Maximum
 * Packet Size @param p that size @param topic_len the bytes of the topic name
 * @param props the bytes of the properties @param u receives U @return TPP_LINK_OK, or an
 * error code as above
 */
int32_t tpp_link_mqtt_unit_size(uint32_t c, int has_p, uint32_t p, uint32_t topic_len,
                                uint32_t props, uint32_t *u);

/** The in-flight limit N: the smaller of 64 and the Receive Maximum of the CONNACK
 * (has_rm 0: absent, 65535). TPP_LINK_MQTT_E_PROTOCOL for 0. @param has_rm non-zero when
 * the CONNACK has a Receive Maximum @param rm the Receive Maximum @param n receives N
 * @return TPP_LINK_OK, or TPP_LINK_MQTT_E_PROTOCOL */
int32_t tpp_link_mqtt_inflight(int has_rm, uint32_t rm, uint32_t *n);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_DRIVERS_MQTT_RULES_H_ */
