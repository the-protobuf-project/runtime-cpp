// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/packet/packet_parse.c
 * Parse of DATA, ACK and HELLO (spec.md sections 3.1 to 3.5), with the drop reason of
 * section 3.6 for every bad input. The checks run in the order of section 3.5 steps 2 and
 * 5; nothing is read before its length is checked.
 * @ingroup link_packet */
#include "tpp/link/core/events/events.h"
#include "tpp/link/core/mem.h"
#include "tpp/link/core/packet/packet.h"
#include "tpp/link/core/packet/packet_wire.h"

/** Records the drop reason and fails. @param o the packet @param reason the TPP_LINK_C_*
 * counter @return TPP_LINK_E_INVALID_ARGUMENT */
static int32_t drop(tpp_link_pkt *o, uint32_t reason) {
    o->drop = (uint8_t)reason;
    return TPP_LINK_E_INVALID_ARGUMENT;
}

/** Reads a packet-level varint (1..3 bytes) at *pos with the range lo..hi; TRUNCATED when
 * cut off, BAD_VARINT otherwise. @param o the packet, for the drop reason @param b the
 * packet bytes @param len the bytes at b @param pos the read position, moved past the
 * varint @param lo the smallest value allowed @param hi the largest value allowed
 * @param value receives the value @return TPP_LINK_OK, or TPP_LINK_E_INVALID_ARGUMENT */
static int32_t packet_varint(tpp_link_pkt *o, const uint8_t *b, uint32_t len,
                             uint32_t *pos, uint32_t lo, uint32_t hi, uint32_t *value) {
    uint32_t used = 0;
    int r = tpp_link_wire_varint(&b[*pos], len - *pos, 3u, value, &used);
    if (r == TPP_LINK_VG_OK && (*value < lo || *value > hi)) {
        r = TPP_LINK_VG_BAD;
    }
    if (r != TPP_LINK_VG_OK) {
        return drop(o, r == TPP_LINK_VG_CUT ? (uint32_t)TPP_LINK_C_TRUNCATED
                                            : (uint32_t)TPP_LINK_C_BAD_VARINT);
    }
    *pos += used;
    return TPP_LINK_OK;
}

/** DATA (section 3.2). body starts after the offset and total_len, so it holds the
 * message header and the payload. @param b the packet bytes @param len the bytes at b
 * @param o the packet, its flags already set @return TPP_LINK_OK, or
 * TPP_LINK_E_INVALID_ARGUMENT with o->drop set */
static int32_t parse_data(const uint8_t *b, uint32_t len, tpp_link_pkt *o) {
    uint32_t pos = TPP_LINK_WIRE_FIXED;
    int frag = (o->flags & TPP_LINK_PF_FRAG) != 0u;
    if ((o->flags & ~(unsigned)(TPP_LINK_PF_FRAG | TPP_LINK_PF_ACKREQ)) != 0u) {
        return drop(o, TPP_LINK_C_RESERVED_FLAG);
    }
    if (len < pos) {
        return drop(o, TPP_LINK_C_TRUNCATED);
    }
    o->channel = (uint8_t)(b[1] >> 4);
    o->kind = (uint8_t)(b[1] & 15u);
    o->seq = b[2];
    if (frag) {
        if (packet_varint(o, b, len, &pos, 0u, TPP_LINK_WIRE_MAX_OFFSET, &o->offset) !=
            TPP_LINK_OK) {
            return TPP_LINK_E_INVALID_ARGUMENT;
        }
        if (o->offset == 0u &&
            packet_varint(o, b, len, &pos, 1u, 65535u, &o->total_len) != TPP_LINK_OK) {
            return TPP_LINK_E_INVALID_ARGUMENT;
        }
    }
    o->body = &b[pos];
    o->body_len = len - pos;
    if (frag && o->offset != 0u && o->body_len == 0u) {
        return drop(o, TPP_LINK_C_BAD_FRAGMENT); /* a continuation carries at least 1
                                                    payload byte (rule 3) */
    }
    return TPP_LINK_OK;
}

/** ACK (section 3.3): bytes after the defined end are ignored. @param b the packet bytes
 * @param len the bytes at b @param o the packet, its flags already set @return
 * TPP_LINK_OK, or TPP_LINK_E_INVALID_ARGUMENT with o->drop set */
static int32_t parse_ack(const uint8_t *b, uint32_t len, tpp_link_pkt *o) {
    uint32_t pos = TPP_LINK_WIRE_FIXED;
    if ((o->flags & ~(unsigned)TPP_LINK_PF_PROGRESS) != 0u) {
        return drop(o, TPP_LINK_C_RESERVED_FLAG);
    }
    if (len < pos) {
        return drop(o, TPP_LINK_C_TRUNCATED);
    }
    o->channel = (uint8_t)(b[1] >> 4);
    o->status = (uint8_t)(b[1] & 15u);
    o->seq = b[2];
    if ((o->flags & TPP_LINK_PF_PROGRESS) == 0u) {
        return TPP_LINK_OK;
    }
    if (o->status != 0u) {
        return drop(
            o,
            TPP_LINK_C_RESERVED_FLAG); /* the status nibble of a progress ACK must be 0 */
    }
    return packet_varint(o, b, len, &pos, 1u, TPP_LINK_WIRE_MAX_OFFSET, &o->offset);
}

/** HELLO (section 3.4): flag bits 3-1, capability bits 7-1 and bytes after the 18th are
 * accepted and ignored. @param b the packet bytes @param len the bytes at b @param o the
 * packet, its flags already set @return TPP_LINK_OK, or TPP_LINK_E_INVALID_ARGUMENT with
 * o->drop set */
static int32_t parse_hello(const uint8_t *b, uint32_t len, tpp_link_pkt *o) {
    if (len < TPP_LINK_WIRE_HELLO) {
        return drop(o, TPP_LINK_C_TRUNCATED);
    }
    o->flags &= TPP_LINK_PF_E;
    o->versions = b[1];
    o->my_nonce = tpp_link_wire_r32(&b[2]);
    o->echo_nonce = tpp_link_wire_r32(&b[6]);
    o->max_packet = (uint16_t)tpp_link_wire_r16(&b[10]);
    o->max_message = (uint16_t)tpp_link_wire_r16(&b[12]);
    o->frag_window = b[14];
    o->capabilities = b[15];
    o->names_count = (uint16_t)tpp_link_wire_r16(&b[16]);
    return tpp_link_wire_hello_bad(o) ? drop(o, TPP_LINK_C_BAD_HELLO) : TPP_LINK_OK;
}

int32_t tpp_link_pkt_parse(const uint8_t *buf, uint32_t len, tpp_link_pkt *out) {
    if (out == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    memset(out, 0, sizeof *out);
    if (buf == NULL && len != 0u) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (len == 0u) {
        return drop(out, TPP_LINK_C_TRUNCATED); /* an empty unit is EMPTY_FRAME, which the
                                                   deframer counts */
    }
    if ((buf[0] & 0xC0u) != 0u) {
        return drop(out, TPP_LINK_C_BAD_FORMAT); /* the format is checked before the type
                                                    (section 3.5 step 2) */
    }
    out->type = (uint8_t)((buf[0] >> 4) & 3u);
    out->flags = (uint8_t)(buf[0] & 15u);
    switch (out->type) {
        case TPP_LINK_PT_HELLO:
            return parse_hello(buf, len, out);
        case TPP_LINK_PT_DATA:
            return parse_data(buf, len, out);
        case TPP_LINK_PT_ACK:
            return parse_ack(buf, len, out);
        default:
            return drop(out, TPP_LINK_C_BAD_TYPE);
    }
}
