// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/packet/packet.c
 * Varints, the message header and the fragment room (spec.md sections 1, 3 and 7.1). Pure
 * functions over bytes: no state, no allocation, every read checks the length first. The
 * packet parser is in packet_parse.c, the builders in packet_put.c.
 * @ingroup link_packet */
#include "tpp/link/core/packet/packet.h"

#include "tpp/link/core/mem.h"
#include "tpp/link/core/packet/packet_wire.h"

int tpp_link_wire_varint(const uint8_t *in, uint32_t len, uint32_t max, uint32_t *value,
                         uint32_t *used) {
    uint32_t v = 0;
    for (uint32_t i = 0; i < max && i < 5u; i++) {
        uint32_t b;
        if (i >= len) {
            return TPP_LINK_VG_CUT;
        }
        b = in[i];
        if (i == 4u && b > 0x0Fu) {
            return TPP_LINK_VG_BAD; /* above 32 bits */
        }
        v |= (b & 0x7Fu) << (7u * i);
        if ((b & 0x80u) == 0u) {
            if (i > 0u && b == 0u) {
                return TPP_LINK_VG_BAD; /* 80 00 and the like: not minimal */
            }
            *value = v;
            *used = i + 1u;
            return TPP_LINK_VG_OK;
        }
    }
    return TPP_LINK_VG_BAD; /* a continuation bit after the last byte allowed */
}

int tpp_link_wire_hello_bad(const tpp_link_pkt *p) {
    uint32_t hi = (uint32_t)p->versions >> 4;
    uint32_t lo = (uint32_t)p->versions & 15u;
    return lo < 1u || lo > hi || p->my_nonce == 0u ||
           p->max_packet < TPP_LINK_MIN_PACKET || p->max_message < 1u ||
           p->frag_window < 1u || p->names_count > TPP_LINK_MAX_NAMES;
}

int32_t tpp_link_varint_get(const uint8_t *in, uint32_t len, uint32_t max_bytes,
                            uint32_t *value, uint32_t *used) {
    if (value == NULL || used == NULL || (in == NULL && len != 0u)) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    return tpp_link_wire_varint(in, len, max_bytes, value, used) == TPP_LINK_VG_OK
               ? TPP_LINK_OK
               : TPP_LINK_E_INVALID_ARGUMENT;
}

int32_t tpp_link_pkt_head(uint32_t kind, const uint8_t *body, uint32_t len,
                          tpp_link_msg_head *out) {
    uint32_t pos = 0;
    uint32_t v = 0;
    uint32_t used = 0;
    if (out == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    memset(out, 0, sizeof *out);
    if (kind > (TPP_LINK_STREAMING ? TPP_LINK_KIND_RGRANT : TPP_LINK_KIND_CANCEL)) {
        return TPP_LINK_E_UNSUPPORTED; /* the caller answers UNSUPPORTED before it looks
                                          for a header (spec.md section 5.4 step 4) */
    }
    if (body == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT; /* every kind has at least 2 header bytes */
    }
    out->kind = (uint8_t)kind;
    if (kind == TPP_LINK_KIND_PUBLISH ||
        kind == TPP_LINK_KIND_REQUEST) { /* id: 1..16383 */
        if (tpp_link_wire_varint(body, len, 2u, &v, &used) != TPP_LINK_VG_OK || v == 0u) {
            return TPP_LINK_E_INVALID_ARGUMENT;
        }
        out->id = (uint16_t)v;
        pos = used;
    }
    if (kind != TPP_LINK_KIND_PUBLISH) { /* call_id: u16, 1..65535 */
        if (len - pos < 2u || tpp_link_wire_r16(&body[pos]) == 0u) {
            return TPP_LINK_E_INVALID_ARGUMENT;
        }
        out->call_id = (uint16_t)tpp_link_wire_r16(&body[pos]);
        pos += 2u;
    }
    if (kind ==
        TPP_LINK_KIND_REQUEST) { /* deadline_ms: varint of 1..3 bytes, 1..2097151 */
        if (tpp_link_wire_varint(&body[pos], len - pos, 3u, &v, &used) !=
                TPP_LINK_VG_OK ||
            v == 0u) {
            return TPP_LINK_E_INVALID_ARGUMENT;
        }
        out->deadline_ms = v;
        pos += used;
    } else if (kind == TPP_LINK_KIND_REPLY) { /* status: u8, kept as it is */
        if (len - pos < 1u) {
            return TPP_LINK_E_INVALID_ARGUMENT;
        }
        out->status = body[pos++];
    } else if ((kind == TPP_LINK_KIND_CANCEL || kind == TPP_LINK_KIND_END) &&
               len != pos) {
        return TPP_LINK_E_INVALID_ARGUMENT; /* CANCEL and END have no payload */
    } else if (kind == TPP_LINK_KIND_GRANT ||
               kind == TPP_LINK_KIND_RGRANT) { /* limit: u8, and no payload */
        if (len - pos != 1u) {
            return TPP_LINK_E_INVALID_ARGUMENT;
        }
        out->limit = body[pos++];
    }
    out->size = (uint8_t)pos;
    return TPP_LINK_OK;
}

int32_t tpp_link_pkt_room(uint32_t packet_size, uint32_t offset, uint32_t head_size,
                          uint32_t *room) {
    uint32_t fixed;
    if (room == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    *room = 0;
    if (offset > TPP_LINK_WIRE_MAX_OFFSET || packet_size > TPP_LINK_MAX_PACKET ||
        head_size > TPP_LINK_MAX_PACKET) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    fixed = TPP_LINK_WIRE_FIXED + (offset >= 0x4000u ? 3u : (offset >= 0x80u ? 2u : 1u)) +
            head_size;
    if (packet_size <= fixed) {
        return TPP_LINK_E_INVALID_ARGUMENT; /* not even 1 payload byte fits */
    }
    *room = packet_size - fixed;
    return TPP_LINK_OK;
}
