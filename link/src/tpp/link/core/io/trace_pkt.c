// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/io/trace_pkt.c
 * PKT_IN and PKT_OUT (trace_pkt.h). A SEALED packet, and a unit that does not parse, has
 * only its type, flags and size: no counter, tag or key byte is ever traced. Empty
 * without TPP_LINK_TRACE.
 * @ingroup link_io */
#include "tpp/link/core/io/trace_pkt.h"

#include "tpp/link/core/api.h"

#if TPP_LINK_TRACE

/** Gives the event of code for a unit of size bytes with control byte control, and the
 * packet p it parsed to (NULL: sealed or not parsed). @param l the link @param code the
 * TPP_LINK_TR_* code @param p the parsed packet, or NULL @param control the control byte
 * @param size the unit size */
static void packet(tpp_link *l, uint32_t code, const tpp_link_pkt *p, uint32_t control,
                   uint32_t size) {
    tpp_link_tr_args a = {0};
    a.size = size;
    a.ptype = (control >> 4) & 3u;
    a.pflags = control & 15u;
    if (p != NULL && p->type == (uint8_t)TPP_LINK_PT_DATA) {
        tpp_link_msg_head h;
        a.channel = p->channel;
        a.kind = p->kind;
        a.seq = p->seq;
        a.ackreq = (p->flags & TPP_LINK_PF_ACKREQ) != 0u ? 1u : 0u;
        if ((p->flags & TPP_LINK_PF_FRAG) != 0u) {
            a.aux = p->offset; /* the fragment offset */
        }
        if (p->channel != 0u &&
            ((p->flags & TPP_LINK_PF_FRAG) == 0u || p->offset == 0u) &&
            tpp_link_pkt_head(p->kind, p->body, p->body_len, &h) == TPP_LINK_OK) {
            a.id = h.id; /* the first fragment or a whole message has the header */
            a.call_id = h.call_id;
        }
    } else if (p != NULL && p->type == (uint8_t)TPP_LINK_PT_ACK) {
        a.channel = p->channel;
        a.seq = p->seq;
        if ((p->flags & TPP_LINK_PF_PROGRESS) != 0u) {
            a.aux = p->offset;
        } else {
            a.status = p->status;
        }
    }
    tpp_link_trace_emit(l, code, &a);
}

void tpp_link_trace_pkt_in(tpp_link *l, const tpp_link_pkt *p, uint32_t control,
                           uint32_t size) {
    packet(l, (uint32_t)TPP_LINK_TR_PKT_IN, p, control, size);
}

void tpp_link_trace_pkt_out(tpp_link *l, const uint8_t *out, uint32_t len) {
    tpp_link_pkt p;
    uint32_t n = len;
    if (l->kept.on_trace == NULL || len == 0u) {
        return;
    }
    if (tpp_link_cfg_crc(&l->kept) != 0 && n > (uint32_t)TPP_LINK_CRC_BYTES) {
        n -= (uint32_t)TPP_LINK_CRC_BYTES;
    }
    packet(l, (uint32_t)TPP_LINK_TR_PKT_OUT,
           ((out[0] >> 4) & 3u) != 3u && tpp_link_pkt_parse(out, n, &p) == TPP_LINK_OK
               ? &p
               : NULL,
           out[0], len);
}

#else
/** An empty translation unit is not allowed by the compilers' pedantic mode: this
 * declaration stands in for the file when the option is off. */
typedef int tpp_link_trace_pkt_c_is_empty_without_the_option;
#endif
