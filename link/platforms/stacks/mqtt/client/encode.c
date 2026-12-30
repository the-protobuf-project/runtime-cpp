// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/mqtt/client/encode.c The packets that the minimal MQTT
 * client writes; see packet.h. @ingroup link_stacks */
#include <stddef.h>
#include <string.h>

#include "link/platforms/stacks/mqtt/client/wire.h"
#include "tpp/link/codes.h"

/* The fixed header of a packet of type_flags whose rest is body bytes: its size in out,
 * or a negative code. */
int32_t tpp_mqtt_head(uint8_t *out, uint32_t cap, uint8_t type_flags, uint32_t body) {
    if (cap < 1u) {
        return TPP_LINK_E_BUFFER_TOO_SMALL;
    }
    out[0] = type_flags;
    const int32_t k = tpp_mqtt_put_varint(out + 1, cap - 1u, body);
    if (k < 0) {
        return k;
    }
    return cap - 1u - (uint32_t)k < body ? TPP_LINK_E_BUFFER_TOO_SMALL
                                         : (int32_t)(1u + (uint32_t)k);
}

/* Writes a 16-bit value and returns the next place. */
uint8_t *tpp_mqtt_put16(uint8_t *o, uint32_t v) {
    o[0] = (uint8_t)(v >> 8);
    o[1] = (uint8_t)v;
    return o + 2;
}

/* Writes a string or binary data with its 16-bit length and returns the next place. */
uint8_t *tpp_mqtt_put_str(uint8_t *o, const uint8_t *s, uint32_t n) {
    o = tpp_mqtt_put16(o, n);
    if (n > 0u) {
        memcpy(o, s, n);
    }
    return o + n;
}

int32_t tpp_mqtt_enc_connect(uint8_t *out, uint32_t cap, const tpp_mqtt_params *p) {
    if (p == NULL || p->client_id == NULL || p->client_id[0] == '\0' ||
        p->keep_alive_s > 65535u || p->receive_max == 0u || p->receive_max > 65535u) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    const uint32_t id = (uint32_t)strlen(p->client_id),
                   user = p->user != NULL ? (uint32_t)strlen(p->user) : 0u;
    const uint32_t pass = p->password != NULL ? p->password_len : 0u;
    if (id > 65535u || user > 65535u || pass > 65535u) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    const uint32_t body = 10u + 4u + 2u + id + (p->user != NULL ? 2u + user : 0u) +
                          (p->password != NULL ? 2u + pass : 0u);
    const int32_t h = tpp_mqtt_head(out, cap, 0x10u, body);
    if (h < 0) {
        return h;
    }
    uint8_t *o = out + h;
    static const uint8_t kName[7] = {0x00, 0x04, 'M', 'Q', 'T', 'T', 0x05};
    memcpy(o, kName, sizeof kName);
    o += sizeof kName;
    *o++ = (uint8_t)(0x02u | (p->user != NULL ? 0x80u : 0u) |
                     (p->password != NULL ? 0x40u
                                          : 0u)); /* Clean Start 1, no will, no retain */
    o = tpp_mqtt_put16(o, p->keep_alive_s);
    *o++ = 3u; /* properties: Receive Maximum only */
    *o++ = 0x21u;
    o = tpp_mqtt_put16(o, p->receive_max);
    o = tpp_mqtt_put_str(o, (const uint8_t *)p->client_id, id);
    if (p->user != NULL) {
        o = tpp_mqtt_put_str(o, (const uint8_t *)p->user, user);
    }
    if (p->password != NULL) {
        o = tpp_mqtt_put_str(o, p->password, pass);
    }
    return (int32_t)(o - out);
}

int32_t tpp_mqtt_enc_subscribe(uint8_t *out, uint32_t cap, uint32_t id,
                               const uint8_t *filter, uint32_t len) {
    if (filter == NULL || len == 0u || len > 65535u || id == 0u || id > 65535u) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    const int32_t h = tpp_mqtt_head(out, cap, 0x82u, 2u + 1u + 2u + len + 1u);
    if (h < 0) {
        return h;
    }
    uint8_t *o = tpp_mqtt_put16(out + h, id);
    *o++ = 0u; /* no properties */
    o = tpp_mqtt_put_str(o, filter, len);
    *o++ = 0x25u; /* QoS 1, No Local 1, Retain As Published 0, Retain Handling 2 */
    return (int32_t)(o - out);
}

int32_t tpp_mqtt_enc_publish(uint8_t *out, uint32_t cap, uint32_t id,
                             const uint8_t *topic, uint32_t topic_len,
                             const uint8_t *payload, uint32_t payload_len) {
    if (topic == NULL || topic_len == 0u || topic_len > 65535u || id == 0u ||
        id > 65535u || (payload == NULL && payload_len > 0u)) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (payload_len > TPP_MQTT_MAX_REMAINING - 5u - topic_len) {
        return TPP_LINK_E_TOO_LARGE;
    }
    const int32_t h =
        tpp_mqtt_head(out, cap, 0x32u, 2u + topic_len + 2u + 1u + payload_len);
    if (h < 0) {
        return h;
    }
    uint8_t *o = tpp_mqtt_put_str(out + h, topic, topic_len);
    o = tpp_mqtt_put16(o, id);
    *o++ = 0u; /* no properties */
    if (payload_len > 0u) {
        memcpy(o, payload, payload_len);
    }
    return (int32_t)(o + payload_len - out);
}

int32_t tpp_mqtt_enc_puback(uint8_t *out, uint32_t cap, uint32_t id, uint32_t reason) {
    if (id == 0u || id > 65535u || reason > 255u) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    const int32_t h = tpp_mqtt_head(out, cap, 0x40u, reason == 0u ? 2u : 3u);
    if (h < 0) {
        return h;
    }
    uint8_t *o = tpp_mqtt_put16(out + h, id);
    if (reason != 0u) {
        *o++ = (uint8_t)reason;
    }
    return (int32_t)(o - out);
}

int32_t tpp_mqtt_enc_pingreq(uint8_t *out, uint32_t cap) {
    return tpp_mqtt_head(out, cap, 0xC0u, 0u);
}

int32_t tpp_mqtt_enc_disconnect(uint8_t *out, uint32_t cap, uint32_t reason) {
    if (reason > 255u) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    const int32_t h = tpp_mqtt_head(out, cap, 0xE0u, reason == 0u ? 0u : 1u);
    if (h < 0) {
        return h;
    }
    if (reason != 0u) {
        out[h] = (uint8_t)reason;
    }
    return h + (reason != 0u ? 1 : 0);
}
