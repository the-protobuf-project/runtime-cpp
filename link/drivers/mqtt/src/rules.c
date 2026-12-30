// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/mqtt/src/rules.c The pure rules of the MQTT 5 binding; see rules.h.
 * @ingroup link_mqtt */
#include "link/drivers/mqtt/src/rules.h"

#include <stddef.h>
#include <string.h>

#include "tpp/link/codes.h"

/// The last level of a topic from the device.
static const char kFrom[] = "from-device";
static const char kTo[] = "to-device";  ///< The last level of a topic to the device.

/** A name byte: A-Z, a-z, 0-9, dot, underscore, hyphen. @param c the byte @return
 * non-zero for a name byte, else 0 */
static int name_byte(uint8_t c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
           c == '.' || c == '_' || c == '-';
}

int32_t tpp_link_mqtt_check_device(const uint8_t *d, uint32_t n) {
    if (d == NULL || n == 0u || n > TPP_LINK_MQTT_DEVICE_MAX) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    for (uint32_t i = 0; i < n; i++) {
        if (!name_byte(d[i])) {
            return TPP_LINK_E_INVALID_ARGUMENT;
        }
    }
    return TPP_LINK_OK;
}

int32_t tpp_link_mqtt_check_prefix(const uint8_t *p, uint32_t n) {
    if (p == NULL || n == 0u || n > TPP_LINK_MQTT_PREFIX_MAX) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    uint32_t level = 0u;
    for (uint32_t i = 0; i < n; i++) {
        if (p[i] == '/') {
            if (level == 0u) {
                return TPP_LINK_E_INVALID_ARGUMENT;
            }
            level = 0u;
        } else if (name_byte(p[i])) {
            level++;
        } else {
            return TPP_LINK_E_INVALID_ARGUMENT;
        }
    }
    return level == 0u ? TPP_LINK_E_INVALID_ARGUMENT : TPP_LINK_OK;
}

/** The last level of a direction and its length; NULL for a value that is no direction.
 * @param dir the direction @param n receives the length @return the last level, or NULL
 */
static const char *leaf(uint32_t dir, uint32_t *n) {
    if (dir == TPP_LINK_MQTT_FROM_DEVICE) {
        *n = (uint32_t)sizeof kFrom - 1u;
        return kFrom;
    }
    if (dir == TPP_LINK_MQTT_TO_DEVICE) {
        *n = (uint32_t)sizeof kTo - 1u;
        return kTo;
    }
    return NULL;
}

int32_t tpp_link_mqtt_topic(const uint8_t *prefix, uint32_t plen, const uint8_t *dev,
                            uint32_t dlen, uint32_t dir, uint8_t *out, uint32_t cap,
                            uint32_t *len) {
    uint32_t ln = 0u;
    const char *l = leaf(dir, &ln);
    if (l == NULL || len == NULL ||
        tpp_link_mqtt_check_prefix(prefix, plen) != TPP_LINK_OK ||
        tpp_link_mqtt_check_device(dev, dlen) != TPP_LINK_OK) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    const uint32_t total = plen + 1u + dlen + 1u + ln;
    if (out == NULL || cap < total) {
        return TPP_LINK_E_BUFFER_TOO_SMALL;
    }
    memcpy(out, prefix, plen);
    out[plen] = '/';
    memcpy(out + plen + 1u, dev, dlen);
    out[plen + 1u + dlen] = '/';
    memcpy(out + plen + 2u + dlen, l, ln);
    *len = total;
    return TPP_LINK_OK;
}

int32_t tpp_link_mqtt_parse_topic(const uint8_t *prefix, uint32_t plen,
                                  const uint8_t *topic, uint32_t tlen, uint32_t dir,
                                  uint32_t *dev_off, uint32_t *dev_len) {
    uint32_t ln = 0u;
    const char *l = leaf(dir, &ln);
    if (l == NULL || prefix == NULL || topic == NULL || dev_off == NULL ||
        dev_len == NULL || tlen < plen + 3u + ln || memcmp(topic, prefix, plen) != 0 ||
        topic[plen] != '/') {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    const uint32_t dlen = tlen - plen - 2u - ln;
    if (topic[plen + 1u + dlen] != '/' || memcmp(topic + plen + 2u + dlen, l, ln) != 0 ||
        tpp_link_mqtt_check_device(topic + plen + 1u, dlen) != TPP_LINK_OK) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    *dev_off = plen + 1u;
    *dev_len = dlen;
    return TPP_LINK_OK;
}

/** The length of the remaining length field for a value (1, 2, 3 or 4). @param v the
 * value @return the bytes of the field */
static uint32_t rl_bytes(uint32_t v) {
    return v < 128u ? 1u : v < 16384u ? 2u : v < 2097152u ? 3u : 4u;
}

/** The size of the whole PUBLISH packet with a payload of u bytes. @param u the payload's
 * bytes @param topic_len the bytes of the topic name @param props the bytes of the
 * properties with their length byte @return the packet's bytes */
static uint32_t packet_size(uint32_t u, uint32_t topic_len, uint32_t props) {
    const uint32_t rem = 2u + topic_len + 2u + props + u;
    return 1u + rl_bytes(rem) + rem;
}

int32_t tpp_link_mqtt_unit_size(uint32_t c, int has_p, uint32_t p, uint32_t topic_len,
                                uint32_t props, uint32_t *u) {
    if (u == NULL || c < TPP_LINK_MQTT_MIN_UNIT) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    uint32_t v = c < 65535u ? c : 65535u;
    if (has_p) {
        while (v > 0u && packet_size(v, topic_len, props) > p) {
            const uint32_t over = packet_size(v, topic_len, props) - p;
            v = over > v ? 0u : v - over;
        }
        while (v > 0u && v < 65535u && v < c &&
               packet_size(v + 1u, topic_len, props) <= p) {
            v++; /* the step down can pass the largest by one where R grows */
        }
    }
    *u = v;
    return v < TPP_LINK_MQTT_MIN_UNIT ? TPP_LINK_MQTT_E_DOWN : TPP_LINK_OK;
}

int32_t tpp_link_mqtt_inflight(int has_rm, uint32_t rm, uint32_t *n) {
    if (n == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    const uint32_t r = has_rm ? rm : 65535u;
    if (r == 0u) {
        return TPP_LINK_MQTT_E_PROTOCOL;
    }
    *n = r < TPP_LINK_MQTT_MAX_INFLIGHT ? r : TPP_LINK_MQTT_MAX_INFLIGHT;
    return TPP_LINK_OK;
}
