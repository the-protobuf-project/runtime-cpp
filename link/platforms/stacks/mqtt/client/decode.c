// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/mqtt/client/decode.c The packets that a broker sends to
 * the minimal MQTT client; see packet.h. @ingroup link_stacks */
#include <stddef.h>
#include <string.h>

#include "link/platforms/stacks/mqtt/client/wire.h"
#include "tpp/link/codes.h"

/// The packet type of a CONNACK (the first byte shifted right by 4).
#define KIND_CONNACK 2u
/// The packet type of a PUBLISH.
#define KIND_PUBLISH 3u
/// The packet type of a PUBACK.
#define KIND_PUBACK 4u
/// The packet type of a SUBACK.
#define KIND_SUBACK 9u
/// The packet type of a PINGRESP.
#define KIND_PINGRESP 13u
/// The packet type of a DISCONNECT.
#define KIND_DISCONNECT 14u

/// True when the rest of the packet is used up. @param r the cursor @return 1 when no
/// byte is left, else 0
static int done(const tpp_mqtt_rd *r) {
    return r->n == 0u;
}

/// Takes one byte. @param r the cursor @return the byte, or -1 when none is left
static int32_t take1(tpp_mqtt_rd *r) {
    const uint8_t *p = tpp_mqtt_rd_take(r, 1u);
    return p == NULL ? -1 : (int32_t)p[0];
}

/** Decodes CONNACK: the session flag, the reason code and the properties the client keeps
 * (such as Receive Maximum). @param r the cursor over the rest of the packet @param ev
 * receives the CONNACK @return TPP_MQTT_EV_CONNACK, MALFORMED or PROTOCOL */
static int32_t connack(tpp_mqtt_rd *r, tpp_mqtt_event *ev) {
    tpp_mqtt_props pr;
    memset(&pr, 0, sizeof pr);
    const int32_t flags = take1(r), reason = take1(r);
    if (flags < 0 || reason < 0) {
        return TPP_MQTT_E_MALFORMED;
    }
    if ((flags & 0xFE) != 0) {
        return TPP_MQTT_E_MALFORMED;
    }
    if (flags == 1) {
        return TPP_MQTT_E_PROTOCOL; /* Session Present with Clean Start 1 */
    }
    const int32_t rc = tpp_mqtt_rd_props(r, &pr);
    if (rc != 0 || !done(r)) {
        return rc != 0 ? rc : TPP_MQTT_E_MALFORMED;
    }
    if ((pr.seen >> 0x24 & 1u) != 0u && pr.max_qos > 1u) {
        return TPP_MQTT_E_PROTOCOL;
    }
    if ((pr.seen >> 0x28 & 1u) != 0u && pr.wildcard > 1u) {
        return TPP_MQTT_E_PROTOCOL;
    }
    tpp_mqtt_connack *c = &ev->connack;
    c->reason = (uint32_t)reason;
    c->receive_max = pr.receive_max;
    c->max_packet = pr.max_packet;
    c->max_qos = pr.max_qos;
    c->wildcard = pr.wildcard;
    c->keep_alive = pr.keep_alive;
    c->alias_max = pr.alias_max;
    c->present = ((pr.seen >> 0x21 & 1u) ? TPP_MQTT_HAS_RECEIVE_MAX : 0u) |
                 ((pr.seen >> 0x27 & 1u) ? TPP_MQTT_HAS_MAX_PACKET : 0u) |
                 ((pr.seen >> 0x24 & 1u) ? TPP_MQTT_HAS_MAX_QOS : 0u) |
                 ((pr.seen >> 0x28 & 1u) ? TPP_MQTT_HAS_WILDCARD : 0u) |
                 ((pr.seen >> 0x13 & 1u) ? TPP_MQTT_HAS_KEEP_ALIVE : 0u) |
                 ((pr.seen >> 0x22 & 1u) ? TPP_MQTT_HAS_ALIAS_MAX : 0u);
    ev->kind = TPP_MQTT_EV_CONNACK;
    ev->reason = (uint32_t)reason;
    return TPP_MQTT_EV_CONNACK;
}

/** Decodes PUBLISH: the topic, the packet id of QoS 1, the properties and the payload.
 * @param r the cursor over the rest of the packet @param flags the low 4 bits of the
 * first byte @param ev receives the MESSAGE; its pointers point into the packet @return
 * TPP_MQTT_EV_MESSAGE, MALFORMED or PROTOCOL */
static int32_t publish(tpp_mqtt_rd *r, uint32_t flags, tpp_mqtt_event *ev) {
    tpp_mqtt_props pr;
    memset(&pr, 0, sizeof pr);
    const uint32_t qos = (flags >> 1) & 3u;
    const uint8_t *topic = NULL;
    uint32_t tlen = 0u, id = 0u;
    if (qos == 3u) {
        return TPP_MQTT_E_MALFORMED;
    }
    if (qos == 2u) {
        return TPP_MQTT_E_PROTOCOL; /* the subscription asked for 1 at most */
    }
    if (tpp_mqtt_rd_str(r, &topic, &tlen) != 0) {
        return TPP_MQTT_E_MALFORMED;
    }
    if (tlen == 0u || memchr(topic, '+', tlen) != NULL ||
        memchr(topic, '#', tlen) != NULL) {
        return TPP_MQTT_E_PROTOCOL; /* no alias was asked for; a name has no wildcard */
    }
    if (qos == 1u && (tpp_mqtt_rd_u16(r, &id) != 0 || id == 0u)) {
        return TPP_MQTT_E_MALFORMED;
    }
    const int32_t rc = tpp_mqtt_rd_props(r, &pr);
    if (rc != 0) {
        return rc;
    }
    if ((pr.seen >> 0x23 & 1u) != 0u) {
        return TPP_MQTT_E_PROTOCOL; /* a Topic Alias: Topic Alias Maximum was 0 */
    }
    ev->kind = TPP_MQTT_EV_MESSAGE;
    ev->id = id;
    ev->topic = topic;
    ev->topic_len = tlen;
    ev->payload = r->p;
    ev->payload_len = r->n;
    return TPP_MQTT_EV_MESSAGE;
}

/// Decodes PUBACK, SUBACK and DISCONNECT: a reason code, a packet identifier, a
/// properties block. @param kind the packet type (KIND_PUBACK, KIND_SUBACK or
/// KIND_DISCONNECT) @param r the cursor over the rest of the packet @param ev receives
/// the PUBACK, SUBACK or LOST event @return the kind of the event, MALFORMED or PROTOCOL
static int32_t acks(uint32_t kind, tpp_mqtt_rd *r, tpp_mqtt_event *ev) {
    tpp_mqtt_props pr;
    memset(&pr, 0, sizeof pr);
    uint32_t id = 0u;
    int32_t reason = 0;
    if (kind == KIND_DISCONNECT) {
        if (r->n > 0u) {
            reason = take1(r);
        }
    } else {
        if (tpp_mqtt_rd_u16(r, &id) != 0 || id == 0u) {
            return TPP_MQTT_E_MALFORMED;
        }
        if (kind == KIND_PUBACK && r->n > 0u) {
            reason = take1(r);
        }
    }
    if (reason < 0) {
        return TPP_MQTT_E_MALFORMED;
    }
    if (kind == KIND_SUBACK || r->n > 0u) {
        const int32_t rc = tpp_mqtt_rd_props(r, &pr);
        if (rc != 0) {
            return rc;
        }
    }
    if (kind == KIND_SUBACK) {
        if (r->n != 1u) {
            return TPP_MQTT_E_MALFORMED; /* one filter for each SUBSCRIBE */
        }
        reason = take1(r);
    }
    if (!done(r)) {
        return TPP_MQTT_E_MALFORMED;
    }
    ev->reason = (uint32_t)reason;
    ev->id = id;
    ev->kind = kind == KIND_PUBACK   ? TPP_MQTT_EV_PUBACK
               : kind == KIND_SUBACK ? TPP_MQTT_EV_SUBACK
                                     : TPP_MQTT_EV_LOST;
    return (int32_t)ev->kind;
}

int32_t tpp_mqtt_decode(const uint8_t *pkt, uint32_t len, tpp_mqtt_event *ev) {
    uint32_t rl = 0u;
    memset(ev, 0, sizeof *ev);
    if (len < 2u) {
        return TPP_MQTT_E_MALFORMED;
    }
    const int32_t k = tpp_mqtt_get_varint(pkt + 1, len - 1u, &rl);
    if (k <= 0 || 1u + (uint32_t)k + rl != len) {
        return TPP_MQTT_E_MALFORMED;
    }
    tpp_mqtt_rd r = {pkt + 1 + k, rl};
    const uint32_t kind = pkt[0] >> 4, flags = pkt[0] & 15u;
    if (kind == KIND_PUBLISH) {
        return publish(&r, flags, ev);
    }
    if (kind != KIND_CONNACK && kind != KIND_PINGRESP && kind != KIND_PUBACK &&
        kind != KIND_SUBACK && kind != KIND_DISCONNECT) {
        return TPP_MQTT_E_PROTOCOL; /* a packet only a client sends */
    }
    if (flags != 0u) {
        return TPP_MQTT_E_MALFORMED;
    }
    if (kind == KIND_CONNACK) {
        return connack(&r, ev);
    }
    if (kind == KIND_PINGRESP) {
        return rl == 0u ? TPP_MQTT_PONG : TPP_MQTT_E_MALFORMED;
    }
    return acks(kind, &r, ev);
}
