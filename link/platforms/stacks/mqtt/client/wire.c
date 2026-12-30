// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/platforms/stacks/mqtt/client/wire.c The variable byte integer, the framing and the reading of properties of the minimal MQTT client; see packet.h and wire.h. @ingroup link_stacks */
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

/// How a property is written. @param id the property identifier @return 0 unknown, 1 byte, 2 two bytes, 4 four bytes, 5 variable byte integer, 6 string or binary data, 7 pair of strings
static uint32_t kind_of(uint32_t id) {
    switch (id) {
        case 0x01:
        case 0x17:
        case 0x19:
        case 0x24:
        case 0x25:
        case 0x28:
        case 0x29:
        case 0x2A:
            return 1u;
        case 0x13:
        case 0x21:
        case 0x22:
        case 0x23:
            return 2u;
        case 0x02:
        case 0x11:
        case 0x18:
        case 0x27:
            return 4u;
        case 0x0B:
            return 5u;
        case 0x03:
        case 0x08:
        case 0x09:
        case 0x12:
        case 0x15:
        case 0x16:
        case 0x1A:
        case 0x1C:
        case 0x1F:
            return 6u;
        case 0x26:
            return 7u;
        default:
            return 0u;
    }
}

/// Reads the value of a property of a kind: the number in *v for the kinds 1 to 5 (0 for the others). @param b the cursor over the properties @param kind the kind, as kind_of gives it @param v receives the number @return 0, or MALFORMED when the value does not fit
static int32_t value_of(tpp_mqtt_rd *b, uint32_t kind, uint32_t *v) {
    const uint8_t *p;
    const uint8_t *s;
    uint32_t n = 0u;
    *v = 0u;
    if (kind == 2u) {
        return tpp_mqtt_rd_u16(b, v);
    }
    if (kind == 1u || kind == 4u) {
        p = tpp_mqtt_rd_take(b, kind);
        if (p == NULL) {
            return TPP_MQTT_E_MALFORMED;
        }
        for (uint32_t i = 0u; i < kind; i++) {
            *v = (*v << 8) | p[i];
        }
        return 0;
    }
    if (kind == 5u) {
        const int32_t k = tpp_mqtt_get_varint(b->p, b->n > 4u ? 4u : b->n, v);
        return k <= 0 || tpp_mqtt_rd_take(b, (uint32_t)k) == NULL ? TPP_MQTT_E_MALFORMED : 0;
    }
    if (tpp_mqtt_rd_str(b, &s, &n) != 0) {
        return TPP_MQTT_E_MALFORMED;
    }
    return kind == 6u ? 0 : tpp_mqtt_rd_str(b, &s, &n);
}

int32_t tpp_mqtt_rd_props(tpp_mqtt_rd *r, tpp_mqtt_props *out) {
    uint32_t len = 0u;
    const int32_t k = tpp_mqtt_get_varint(r->p, r->n, &len);
    if (k <= 0 || tpp_mqtt_rd_take(r, (uint32_t)k) == NULL) {
        return TPP_MQTT_E_MALFORMED;
    }
    tpp_mqtt_rd b = {tpp_mqtt_rd_take(r, len), len};
    if (b.p == NULL) {
        return TPP_MQTT_E_MALFORMED;
    }
    while (b.n > 0u) {
        const uint32_t id = b.p[0], kind = kind_of(id), bit = id < 64u ? 1u : 0u;
        uint32_t v = 0u;
        b.p++;
        b.n--;
        if (kind == 0u) {
            return TPP_MQTT_E_MALFORMED;
        }
        if (value_of(&b, kind, &v) != 0) {
            return TPP_MQTT_E_MALFORMED;
        }
        if (bit && (out->seen >> id & 1u) && id != 0x26u && id != 0x0Bu) {
            return TPP_MQTT_E_PROTOCOL;
        }
        if (bit) {
            out->seen |= (uint64_t)1u << id;
        }
        switch (id) {
            case 0x21:
                out->receive_max = v;
                break;
            case 0x27:
                out->max_packet = v;
                break;
            case 0x13:
                out->keep_alive = v;
                break;
            case 0x22:
                out->alias_max = v;
                break;
            case 0x24:
                out->max_qos = v;
                break;
            case 0x28:
                out->wildcard = v;
                break;
            default:
                break;
        }
    }
    return 0;
}
