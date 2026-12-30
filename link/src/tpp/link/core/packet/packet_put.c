// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/src/tpp/link/core/packet/packet_put.c
 * Builders of HELLO, DATA and ACK, the varint writer and the fragment room (spec.md sections 3, 6.1 and 7.1). Nothing is
 * written past cap: a counting writer stores a byte only below cap and counts every byte asked for.
 * @ingroup link_packet */
#include "tpp/link/core/mem.h"
#include "tpp/link/core/packet/packet.h"
#include "tpp/link/core/packet/packet_wire.h"

/** The writer: n counts every byte asked for; n > cap at the end means the buffer was too small. */
typedef struct {
    uint8_t *p;                                                                       /**< the output buffer */
    /** @{ */ uint32_t cap, n; /**< the bytes at p, and the bytes asked for so far */ /** @} */
} wr_t;

/** Writes one byte when it fits; the count goes on, so a short buffer shows in w->n. @param w the writer @param b the byte */
static void w8(wr_t *w, uint32_t b) {
    if (w->n < w->cap) {
        w->p[w->n] = (uint8_t)b;
    }
    w->n++;
}

/** Writes 16 bits, little-endian. @param w the writer @param v the value */
static void w16(wr_t *w, uint32_t v) {
    w8(w, v & 0xFFu);
    w8(w, (v >> 8) & 0xFFu);
}

/** Writes a varint: 7 bits a byte, the high bit set on every byte but the last. @param w the writer @param v the value */
static void wv(wr_t *w, uint32_t v) {
    for (; v >= 0x80u; v >>= 7) {
        w8(w, (v & 0x7Fu) | 0x80u);
    }
    w8(w, v);
}

/** Starts a build: *len = 0, then the common argument checks. @param w the writer to start @param p the input object, which must not be NULL @param out the output buffer @param cap the bytes at out @param len set to 0 @return TPP_LINK_OK, or TPP_LINK_E_INVALID_ARGUMENT */
static int32_t w_begin(wr_t *w, const void *p, uint8_t *out, uint32_t cap, uint32_t *len) {
    if (len == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    *len = 0;
    if (p == NULL || (out == NULL && cap != 0u)) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    w->p = out;
    w->cap = cap;
    w->n = 0;
    return TPP_LINK_OK;
}

/** Ends a build: *len is the byte count, or the size that was needed when cap was short. @param w the writer @param len receives the byte count @return TPP_LINK_OK, or TPP_LINK_E_BUFFER_TOO_SMALL */
static int32_t w_end(const wr_t *w, uint32_t *len) {
    if (w->n > w->cap) {
        *len = w->n;
        return TPP_LINK_E_BUFFER_TOO_SMALL;
    }
    *len = w->n;
    return TPP_LINK_OK;
}

int32_t tpp_link_varint_put(uint32_t value, uint8_t *out, uint32_t cap, uint32_t *used) {
    wr_t w;
    /* No input object here, so not w_begin (its check of p would need a pointer to the writer): the same checks, inline. */
    if (used == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    *used = 0;
    if (out == NULL && cap != 0u) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    w.p = out;
    w.cap = cap;
    w.n = 0;
    wv(&w, value);
    return w_end(&w, used);
}

/** The message header of h (section 7.1); a field out of range or an unknown kind is INVALID_ARGUMENT. @param w the writer @param h the header @return TPP_LINK_OK, or TPP_LINK_E_INVALID_ARGUMENT */
static int32_t put_head(wr_t *w, const tpp_link_msg_head *h) {
    uint32_t k = h->kind;
    if (k > (TPP_LINK_STREAMING ? TPP_LINK_KIND_RGRANT : TPP_LINK_KIND_CANCEL)) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (k <= TPP_LINK_KIND_REQUEST) {
        if (h->id == 0u || h->id > TPP_LINK_WIRE_MAX_ID) {
            return TPP_LINK_E_INVALID_ARGUMENT;
        }
        wv(w, h->id);
    }
    if (k != TPP_LINK_KIND_PUBLISH) {
        if (h->call_id == 0u) {
            return TPP_LINK_E_INVALID_ARGUMENT;
        }
        w16(w, h->call_id);
    }
    if (k == TPP_LINK_KIND_REQUEST) {
        if (h->deadline_ms == 0u || h->deadline_ms > TPP_LINK_MAX_DEADLINE_MS) {
            return TPP_LINK_E_INVALID_ARGUMENT;
        }
        wv(w, h->deadline_ms);
    } else if (k == TPP_LINK_KIND_REPLY || k == TPP_LINK_KIND_GRANT || k == TPP_LINK_KIND_RGRANT) {
        w8(w, k == TPP_LINK_KIND_REPLY ? h->status : h->limit);
    }
    return TPP_LINK_OK;
}

int32_t tpp_link_pkt_put_hello(const tpp_link_pkt *p, uint8_t *out, uint32_t cap, uint32_t *len) {
    wr_t w;
    if (w_begin(&w, p, out, cap, len) != TPP_LINK_OK || tpp_link_wire_hello_bad(p) != 0) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    w8(&w, p->flags & TPP_LINK_PF_E); /* format 0, type 0; bits 3-1 are sent as 0 */
    w8(&w, p->versions);
    w16(&w, p->my_nonce & 0xFFFFu);
    w16(&w, p->my_nonce >> 16);
    w16(&w, p->echo_nonce & 0xFFFFu);
    w16(&w, p->echo_nonce >> 16);
    w16(&w, p->max_packet);
    w16(&w, p->max_message);
    w8(&w, p->frag_window);
    w8(&w,
       p->capabilities &
           ((TPP_LINK_STREAMING ? 0xF1u : 1u) |
            (TPP_LINK_SECURITY
                 ? 2u
                 : 0u))); /* RELIABLE (bit 0), SECURE (bit 1, a required side) and, with streaming, stream_window (bits 7-4); the other bits are sent as 0 */
    w16(&w, p->names_count);
    return w_end(&w, len);
}

int32_t tpp_link_pkt_put_data(const tpp_link_pkt *p, const tpp_link_msg_head *h, uint8_t *out, uint32_t cap, uint32_t *len) {
    wr_t w;
    uint32_t frag;
    if (w_begin(&w, p, out, cap, len) != TPP_LINK_OK || (p->body == NULL && p->body_len != 0u) || p->body_len > TPP_LINK_MAX_PACKET ||
        (p->flags & ~(unsigned)(TPP_LINK_PF_FRAG | TPP_LINK_PF_ACKREQ)) != 0u || p->channel > 15u || p->kind > 15u) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    frag = p->flags & TPP_LINK_PF_FRAG;
    if (h != NULL && ((frag != 0u && p->offset != 0u) || h->kind != p->kind)) {
        return TPP_LINK_E_INVALID_ARGUMENT; /* only a whole message or a first fragment carries the header */
    }
    w8(&w, 0x10u | p->flags);
    w8(&w, ((uint32_t)p->channel << 4) | p->kind);
    w8(&w, p->seq);
    if (frag != 0u) { /* a fragment carries at least 1 payload byte (3.2 rule 3) and offset 0 sends total_len >= body_len */
        if (p->offset > TPP_LINK_WIRE_MAX_OFFSET || p->body_len == 0u ||
            (p->offset == 0u && (p->total_len == 0u || p->total_len > TPP_LINK_MAX_MESSAGE || p->body_len > p->total_len))) {
            return TPP_LINK_E_INVALID_ARGUMENT;
        }
        wv(&w, p->offset);
        if (p->offset == 0u) {
            wv(&w, p->total_len);
        }
    }
    if (h != NULL && put_head(&w, h) != TPP_LINK_OK) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (p->body_len != 0u && w.n <= cap && cap - w.n >= p->body_len) {
        memcpy(&out[w.n], p->body, p->body_len);
    }
    w.n += p->body_len; /* body_len <= 65535: no wrap */
    return w_end(&w, len);
}

int32_t tpp_link_pkt_put_ack(const tpp_link_pkt *p, uint8_t *out, uint32_t cap, uint32_t *len) {
    wr_t w;
    uint32_t progress;
    if (w_begin(&w, p, out, cap, len) != TPP_LINK_OK || (p->flags & ~(unsigned)TPP_LINK_PF_PROGRESS) != 0u || p->channel > 15u ||
        p->status > (uint32_t)(TPP_LINK_SECURITY ? TPP_LINK_AS_AUTH : TPP_LINK_AS_MALFORMED)) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    progress = p->flags & TPP_LINK_PF_PROGRESS;
    if (progress != 0u && (p->status != 0u || p->offset == 0u || p->offset > TPP_LINK_WIRE_MAX_OFFSET)) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    w8(&w, 0x20u | progress);
    w8(&w, ((uint32_t)p->channel << 4) | p->status);
    w8(&w, p->seq);
    if (progress != 0u) {
        wv(&w, p->offset);
    }
    return w_end(&w, len);
}

int32_t tpp_link_pkt_room(uint32_t packet_size, uint32_t offset, uint32_t head_size, uint32_t *room) {
    uint32_t fixed;
    if (room == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    *room = 0;
    if (offset > TPP_LINK_WIRE_MAX_OFFSET || packet_size > TPP_LINK_MAX_PACKET || head_size > TPP_LINK_MAX_PACKET) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    fixed = TPP_LINK_WIRE_FIXED + (offset >= 0x4000u ? 3u : (offset >= 0x80u ? 2u : 1u)) + head_size;
    if (packet_size <= fixed) {
        return TPP_LINK_E_INVALID_ARGUMENT; /* not even 1 payload byte fits */
    }
    *room = packet_size - fixed;
    return TPP_LINK_OK;
}
