// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/mqtt/client/peer.c The side of a broker in the codec of
 * the minimal MQTT client, for tests; see peer.h. @ingroup link_stacks */
#include <stddef.h>
#include <string.h>

#include "link/platforms/stacks/mqtt/client/peer.h"
#include "link/platforms/stacks/mqtt/client/wire.h"
#include "tpp/link/codes.h"

uint32_t tpp_mqtt_peer_type(const uint8_t *pkt) {
    return (uint32_t)pkt[0] >> 4;
}

/// Finds the body of a packet of the type and flags given. @param pkt the packet
/// @param len the bytes at pkt @param type_flags the first byte it must have @param r
/// receives a cursor over the body @return 0, or MALFORMED
static int32_t body_of(const uint8_t *pkt, uint32_t len, uint32_t type_flags,
                       tpp_mqtt_rd *r) {
    uint32_t rl = 0u;
    if (len < 2u || pkt[0] != type_flags) {
        return TPP_MQTT_E_MALFORMED;
    }
    const int32_t k = tpp_mqtt_get_varint(pkt + 1, len - 1u, &rl);
    if (k <= 0 || 1u + (uint32_t)k + rl != len) {
        return TPP_MQTT_E_MALFORMED;
    }
    r->p = pkt + 1 + k;
    r->n = rl;
    return 0;
}

int32_t tpp_mqtt_peer_dec_connect(const uint8_t *pkt, uint32_t len,
                                  tpp_mqtt_peer_connect *out) {
    tpp_mqtt_rd r;
    tpp_mqtt_props pr;
    static const uint8_t kName[7] = {0x00, 0x04, 'M', 'Q', 'T', 'T', 0x05};
    uint32_t flags, ka = 0u;
    int32_t rc = body_of(pkt, len, 0x10u, &r);
    memset(out, 0, sizeof *out);
    memset(&pr, 0, sizeof pr);
    if (rc != 0) {
        return rc;
    }
    const uint8_t *h = tpp_mqtt_rd_take(&r, 8u);
    if (h == NULL) {
        return TPP_MQTT_E_MALFORMED;
    }
    if (memcmp(h, kName, sizeof kName) != 0) {
        return TPP_MQTT_E_PROTOCOL;
    }
    flags = h[7];
    if ((flags & 1u) != 0u) {
        return TPP_MQTT_E_PROTOCOL; /* the reserved bit */
    }
    if (tpp_mqtt_rd_u16(&r, &ka) != 0) {
        return TPP_MQTT_E_MALFORMED;
    }
    rc = tpp_mqtt_rd_props(&r, &pr);
    if (rc != 0) {
        return rc;
    }
    out->flags = flags;
    out->keep_alive = ka;
    out->receive_max = pr.receive_max;
    out->props_seen = pr.seen;
    if (tpp_mqtt_rd_str(&r, &out->client_id, &out->client_id_len) != 0) {
        return TPP_MQTT_E_MALFORMED;
    }
    if ((flags & 0x04u) !=
        0u) { /* a will: its properties and its topic and payload are in the way */
        tpp_mqtt_props wp;
        const uint8_t *t, *m;
        uint32_t n;
        memset(&wp, 0, sizeof wp);
        if (tpp_mqtt_rd_props(&r, &wp) != 0 || tpp_mqtt_rd_str(&r, &t, &n) != 0 ||
            tpp_mqtt_rd_str(&r, &m, &n) != 0) {
            return TPP_MQTT_E_MALFORMED;
        }
    }
    if ((flags & 0x80u) != 0u && tpp_mqtt_rd_str(&r, &out->user, &out->user_len) != 0) {
        return TPP_MQTT_E_MALFORMED;
    }
    if ((flags & 0x40u) != 0u &&
        tpp_mqtt_rd_str(&r, &out->password, &out->password_len) != 0) {
        return TPP_MQTT_E_MALFORMED;
    }
    return r.n == 0u ? 0 : TPP_MQTT_E_MALFORMED;
}

int32_t tpp_mqtt_peer_dec_subscribe(const uint8_t *pkt, uint32_t len,
                                    tpp_mqtt_peer_subscribe *out) {
    tpp_mqtt_rd r;
    tpp_mqtt_props pr;
    memset(&pr, 0, sizeof pr);
    int32_t rc = body_of(pkt, len, 0x82u, &r);
    if (rc != 0) {
        return rc;
    }
    if (tpp_mqtt_rd_u16(&r, &out->id) != 0 || out->id == 0u) {
        return TPP_MQTT_E_MALFORMED;
    }
    rc = tpp_mqtt_rd_props(&r, &pr);
    if (rc != 0) {
        return rc;
    }
    if (tpp_mqtt_rd_str(&r, &out->filter, &out->filter_len) != 0 || r.n != 1u) {
        return TPP_MQTT_E_MALFORMED;
    }
    out->options = r.p[0];
    return 0;
}

int32_t tpp_mqtt_peer_dec_other(const uint8_t *pkt, uint32_t len, tpp_mqtt_event *ev) {
    if (len == 2u && pkt[0] == 0xC0u && pkt[1] == 0u) {
        memset(ev, 0, sizeof *ev);
        return TPP_MQTT_PONG; /* a PINGREQ */
    }
    return tpp_mqtt_decode(
        pkt, len, ev); /* PUBLISH, PUBACK and DISCONNECT have the same form both ways */
}
