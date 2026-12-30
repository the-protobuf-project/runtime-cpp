// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/mqtt/client/wire.c The variable byte integer, the framing
 * and the cursor over a packet of the minimal MQTT client (the properties are read in
 * props.c); see packet.h and wire.h. @ingroup link_stacks */
#include <stddef.h>

#include "link/platforms/stacks/mqtt/client/wire.h"
#include "tpp/link/codes.h"

int32_t tpp_mqtt_put_varint(uint8_t *out, uint32_t cap, uint32_t v) {
    if (v > TPP_MQTT_MAX_REMAINING) {
        return TPP_MQTT_E_MALFORMED;
    }
    uint32_t n = 0u;
    do {
        if (n >= cap) {
            return TPP_LINK_E_BUFFER_TOO_SMALL;
        }
        uint8_t b = (uint8_t)(v & 0x7Fu);
        v >>= 7;
        out[n++] = v != 0u ? (uint8_t)(b | 0x80u) : b;
    } while (v != 0u);
    return (int32_t)n;
}

int32_t tpp_mqtt_get_varint(const uint8_t *b, uint32_t n, uint32_t *v) {
    uint32_t value = 0u;
    for (uint32_t i = 0u; i < 4u; i++) {
        if (i >= n) {
            return 0;
        }
        value |= (uint32_t)(b[i] & 0x7Fu) << (7u * i);
        if ((b[i] & 0x80u) == 0u) {
            if (i > 0u && b[i] == 0u) {
                return TPP_MQTT_E_MALFORMED; /* longer than it needs to be */
            }
            *v = value;
            return (int32_t)(i + 1u);
        }
    }
    return TPP_MQTT_E_MALFORMED;
}

int32_t tpp_mqtt_frame(const uint8_t *b, uint32_t n, uint32_t *total) {
    uint32_t rl = 0u;
    if (n < 2u) {
        return 0;
    }
    const int32_t k = tpp_mqtt_get_varint(b + 1, n - 1u, &rl);
    if (k <= 0) {
        return k;
    }
    *total = 1u + (uint32_t)k + rl;
    return 1;
}

const uint8_t *tpp_mqtt_rd_take(tpp_mqtt_rd *r, uint32_t n) {
    if (r->n < n) {
        return NULL;
    }
    const uint8_t *p = r->p;
    r->p += n;
    r->n -= n;
    return p;
}

int32_t tpp_mqtt_rd_u16(tpp_mqtt_rd *r, uint32_t *v) {
    const uint8_t *p = tpp_mqtt_rd_take(r, 2u);
    if (p == NULL) {
        return TPP_MQTT_E_MALFORMED;
    }
    *v = ((uint32_t)p[0] << 8) | p[1];
    return 0;
}

int32_t tpp_mqtt_rd_str(tpp_mqtt_rd *r, const uint8_t **s, uint32_t *n) {
    uint32_t len = 0u;
    if (tpp_mqtt_rd_u16(r, &len) != 0) {
        return TPP_MQTT_E_MALFORMED;
    }
    *s = tpp_mqtt_rd_take(r, len);
    *n = len;
    return *s == NULL ? TPP_MQTT_E_MALFORMED : 0;
}
