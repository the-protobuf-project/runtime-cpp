// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/mqtt/client/peer_enc.c What a broker writes, for tests of
 * the minimal MQTT client; see peer.h. @ingroup link_stacks */
#include <stddef.h>
#include <string.h>

#include "link/platforms/stacks/mqtt/client/peer.h"
#include "link/platforms/stacks/mqtt/client/wire.h"
#include "tpp/link/codes.h"

/// Writes a numeric property: its identifier and the value, big endian. @param o where to
/// write @param id the property identifier @param v the value @param n the bytes of the
/// value (1, 2 or 4) @return the next place
static uint8_t *put_num(uint8_t *o, uint8_t id, uint32_t v, uint32_t n) {
    *o++ = id;
    for (uint32_t i = n; i > 0u; i--) {
        *o++ = (uint8_t)(v >> (8u * (i - 1u)));
    }
    return o;
}

int32_t tpp_mqtt_peer_enc_connack(uint8_t *out, uint32_t cap, const tpp_mqtt_connack *c,
                                  uint32_t session_present, const uint8_t *extra,
                                  uint32_t extra_len) {
    uint8_t props[64];
    uint8_t *o = props;
    if ((c->present & TPP_MQTT_HAS_RECEIVE_MAX) != 0u) {
        o = put_num(o, 0x21u, c->receive_max, 2u);
    }
    if ((c->present & TPP_MQTT_HAS_MAX_PACKET) != 0u) {
        o = put_num(o, 0x27u, c->max_packet, 4u);
    }
    if ((c->present & TPP_MQTT_HAS_MAX_QOS) != 0u) {
        o = put_num(o, 0x24u, c->max_qos, 1u);
    }
    if ((c->present & TPP_MQTT_HAS_WILDCARD) != 0u) {
        o = put_num(o, 0x28u, c->wildcard, 1u);
    }
    if ((c->present & TPP_MQTT_HAS_KEEP_ALIVE) != 0u) {
        o = put_num(o, 0x13u, c->keep_alive, 2u);
    }
    if ((c->present & TPP_MQTT_HAS_ALIAS_MAX) != 0u) {
        o = put_num(o, 0x22u, c->alias_max, 2u);
    }
    const uint32_t n = (uint32_t)(o - props);
    if (extra_len > sizeof props - n) {
        return TPP_LINK_E_BUFFER_TOO_SMALL;
    }
    if (extra_len > 0u) {
        memcpy(o, extra, extra_len);
    }
    const uint32_t total = n + extra_len;
    uint8_t pl[4];
    const int32_t pk = tpp_mqtt_put_varint(pl, sizeof pl, total);
    const int32_t h = tpp_mqtt_head(out, cap, 0x20u, 2u + (uint32_t)pk + total);
    if (pk < 0 || h < 0) {
        return pk < 0 ? pk : h;
    }
    uint8_t *w = out + h;
    *w++ = (uint8_t)(session_present & 1u);
    *w++ = (uint8_t)c->reason;
    memcpy(w, pl, (size_t)pk);
    w += pk;
    memcpy(w, props, total);
    return (int32_t)(w + total - out);
}

int32_t tpp_mqtt_peer_enc_suback(uint8_t *out, uint32_t cap, uint32_t id,
                                 uint32_t reason) {
    const int32_t h = tpp_mqtt_head(out, cap, 0x90u, 4u);
    if (h < 0) {
        return h;
    }
    uint8_t *o = tpp_mqtt_put16(out + h, id);
    *o++ = 0u;
    *o++ = (uint8_t)reason;
    return (int32_t)(o - out);
}

int32_t tpp_mqtt_peer_enc_puback(uint8_t *out, uint32_t cap, uint32_t id, uint32_t reason,
                                 int long_form) {
    const int32_t h = tpp_mqtt_head(out, cap, 0x40u, long_form || reason != 0u ? 3u : 2u);
    if (h < 0) {
        return h;
    }
    uint8_t *o = tpp_mqtt_put16(out + h, id);
    if (long_form || reason != 0u) {
        *o++ = (uint8_t)reason;
    }
    return (int32_t)(o - out);
}

int32_t tpp_mqtt_peer_enc_publish(uint8_t *out, uint32_t cap, uint32_t qos, uint32_t id,
                                  const uint8_t *topic, uint32_t topic_len,
                                  const uint8_t *payload, uint32_t payload_len,
                                  const uint8_t *props, uint32_t props_len, uint32_t dup,
                                  uint32_t retain) {
    uint8_t pl[4];
    const int32_t pk = tpp_mqtt_put_varint(pl, sizeof pl, props_len);
    if (pk < 0) {
        return pk;
    }
    const uint32_t body =
        2u + topic_len + (qos > 0u ? 2u : 0u) + (uint32_t)pk + props_len + payload_len;
    const int32_t h = tpp_mqtt_head(
        out, cap, (uint8_t)(0x30u | (dup << 3) | (qos << 1) | retain), body);
    if (h < 0) {
        return h;
    }
    uint8_t *o = tpp_mqtt_put_str(out + h, topic, topic_len);
    if (qos > 0u) {
        o = tpp_mqtt_put16(o, id);
    }
    memcpy(o, pl, (size_t)pk);
    o += pk;
    if (props_len > 0u) {
        memcpy(o, props, props_len);
    }
    o += props_len;
    if (payload_len > 0u) {
        memcpy(o, payload, payload_len);
    }
    return (int32_t)(o + payload_len - out);
}

int32_t tpp_mqtt_peer_enc_pingresp(uint8_t *out, uint32_t cap) {
    return tpp_mqtt_head(out, cap, 0xD0u, 0u);
}

int32_t tpp_mqtt_peer_enc_disconnect(uint8_t *out, uint32_t cap, uint32_t reason,
                                     int with_string) {
    static const uint8_t kString[] = {0x1F, 0x00, 0x02, 'o', 'k'};
    if (reason == 0u && !with_string) {
        return tpp_mqtt_head(out, cap, 0xE0u, 0u);
    }
    const uint32_t body = with_string ? 2u + (uint32_t)sizeof kString : 1u;
    const int32_t h = tpp_mqtt_head(out, cap, 0xE0u, body);
    if (h < 0) {
        return h;
    }
    uint8_t *o = out + h;
    *o++ = (uint8_t)reason;
    if (with_string) {
        *o++ = (uint8_t)sizeof kString;
        memcpy(o, kString, sizeof kString);
        o += sizeof kString;
    }
    return (int32_t)(o - out);
}
