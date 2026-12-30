// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/data/trace_msg.c
 * The trace sites that read the channels and the call tables (trace_msg.h). Empty without
 * TPP_LINK_TRACE.
 * @ingroup link_data */
#include "tpp/link/core/data/trace_msg.h"

#include "tpp/link/core/data/call/calls_out_int.h"
#include "tpp/link/core/layout.h"
#include "tpp/link/core/data/message/messages.h"
#include "tpp/link/core/data/stream/strm.h"
#include "tpp/link/core/data/stream/strm_int.h"

#if TPP_LINK_TRACE

/// True for a message that goes from the caller to the callee (or from a publisher to its
/// receiver): everything but REPLY, RITEM and GRANT. @param kind the kind of the message
/// @return 1 or 0
static uint32_t toward(uint32_t kind) {
    return kind != (uint32_t)TPP_LINK_KIND_REPLY &&
                   kind != (uint32_t)TPP_LINK_KIND_RITEM &&
                   kind != (uint32_t)TPP_LINK_KIND_GRANT
               ? 1u
               : 0u;
}

/// The side of an event of a message of kind that this end sent: 0 when it issued the
/// call or message, 1 when the peer did. @param kind the kind of the message @return 0 or
/// 1
static uint32_t sent(uint32_t kind) {
    return 1u - toward(kind);
}

/// The id of an event: the method or topic id only for the kinds that carry one.
/// @param kind the kind of the message @param id the method or topic id @return id, or 0
static uint32_t named(uint32_t kind, uint32_t id) {
    return kind == (uint32_t)TPP_LINK_KIND_PUBLISH ||
                   kind == (uint32_t)TPP_LINK_KIND_REQUEST
               ? id
               : 0u;
}

void tpp_link_trace_queued(tpp_link *l, const tpp_link_tx_req *r) {
    if (r->channel != 0u && r->kind != (uint8_t)TPP_LINK_KIND_REQUEST &&
        r->kind != (uint8_t)TPP_LINK_KIND_REPLY) {
        TPP_LINK_TR(l, TPP_LINK_TR_START, .side = sent(r->kind), .channel = r->channel,
                    .kind = r->kind, .id = named(r->kind, r->id), .call_id = r->call_id,
                    .ackreq = r->ackreq, .size = r->payload_len);
    }
}

void tpp_link_trace_entry(tpp_link *l, uint32_t channel, uint32_t kind,
                          uint32_t call_index) {
#if TPP_LINK_STREAMING
    if (kind != (uint32_t)TPP_LINK_KIND_CANCEL &&
        call_index < (uint32_t)l->kept.max_calls) {
        const uint32_t id = tpp_link_strm_by_caller(kind)
                                ? tpp_link_out_c(l, call_index)->call_id
                                : tpp_link_in_c(l, call_index)->call_id;
        TPP_LINK_TR(l, TPP_LINK_TR_START, .side = sent(kind), .channel = channel,
                    .kind = kind, .call_id = id, .ackreq = 1u);
    }
#else
    (void)l;
    (void)channel;
    (void)kind;
    (void)call_index;
#endif
}

/// The bytes of the body of the packet that carries n payload bytes of m from offset: the
/// message head too in the first fragment (what the Go, Kotlin and Rust cores report as
/// size). @param offset the payload offset of the packet @param m the message @param n
/// the payload bytes of the packet @return the bytes of the body
static uint32_t body_size(uint32_t offset, const tpp_link_chtx_msg *m, uint32_t n) {
    return n + (offset == 0u && m->has_head != 0u ? (uint32_t)m->head_size : 0u);
}

void tpp_link_trace_taken(tpp_link *l, uint32_t ch, const tpp_link_channel *c,
                          const tpp_link_chtx_msg *m, uint32_t n) {
    uint32_t code = (uint32_t)TPP_LINK_TR_FIRST_OUT;
    uint32_t aux = 0u;
    const int first = c->next_offset == 0u && (c->flags & TPP_LINK_CF_RETX) == 0u;
    if (ch == 0u) {
        return;
    }
    if ((c->flags & TPP_LINK_CF_RETX) !=
        0u) { /* a timer ran out: the number of the retry */
        code = (uint32_t)TPP_LINK_TR_RETX;
        aux = c->if_retries;
    } else if (first && c->if_sends > 1u) { /* the first packet of a resend after BUSY:
                                               the number of the resend */
        code = (uint32_t)TPP_LINK_TR_RETX;
        aux = (uint32_t)c->if_sends - 1u;
    } else if (!first) {
        return;
    }
#if TPP_LINK_CALLS
    if (code == (uint32_t)TPP_LINK_TR_RETX && m->kind == (uint8_t)TPP_LINK_KIND_REQUEST &&
        c->if_slot_or_call <= l->kept.tx_slots) {
        const uint32_t i = tpp_link_txs_c(l, c->if_slot_or_call)
                               ->call_index; /* the retransmissions of the call are kept
                                                in the entry: DONE tells them */
        if (i < (uint32_t)l->kept.max_calls &&
            tpp_link_out_c(l, i)->call_id == m->head.call_id &&
            tpp_link_out_c(l, i)->spare[1] < 0xFCu) {
            tpp_link_out(l, i)->spare[1] = (uint8_t)(tpp_link_out_c(l, i)->spare[1] +
                                                     (1u << TPP_LINK_COF_RETX_SHIFT));
        }
    }
#endif
    TPP_LINK_TR(l, code, .side = sent(m->kind), .channel = ch, .kind = m->kind,
                .id = named(m->kind, m->head.id), .call_id = m->head.call_id,
                .ackreq = 1u, .seq = c->if_seq, .size = body_size(c->next_offset, m, n),
                .aux = aux);
}

void tpp_link_trace_be(tpp_link *l, uint32_t ch, const tpp_link_tx_slot *s,
                       const tpp_link_chtx_msg *m, uint32_t n) {
    if (ch == 0u) {
        return;
    }
    if (s->next_offset == 0u) {
        TPP_LINK_TR(l, TPP_LINK_TR_FIRST_OUT, .channel = ch, .kind = m->kind,
                    .id = named(m->kind, m->head.id), .seq = s->seq,
                    .size = body_size(0u, m, n));
    }
    if (s->next_offset + n >=
        s->length) { /* nothing is kept after the last packet: a best-effort message is
                        done when it is taken */
        TPP_LINK_TR(l, TPP_LINK_TR_DONE, .channel = ch, .kind = m->kind,
                    .id = named(m->kind, m->head.id), .seq = s->seq);
    }
}

void tpp_link_trace_acked(tpp_link *l, const tpp_link_channel *c,
                          const tpp_link_pkt *ack) {
    uint32_t kind, id = 0u, call_id = 0u;
    if (ack->channel == 0u) {
        return;
    }
    if ((c->flags & TPP_LINK_CF_CANCEL_IN_FLIGHT) !=
        0u) { /* built from a call entry: END, GRANT, RGRANT, or a CANCEL (0) */
        kind = tpp_link_chtx_entry_kind(c);
        call_id = kind != 0u ? c->sent_end
                             : (c->if_slot_or_call < l->kept.max_calls
                                    ? tpp_link_out_c(l, c->if_slot_or_call)->call_id
                                    : 0u);
        kind = kind != 0u ? kind : (uint32_t)TPP_LINK_KIND_CANCEL;
    } else {
        const tpp_link_tx_slot *s = tpp_link_txs_c(l, c->if_slot_or_call);
        kind = s->kind_flags & 15u;
        id = s->id;
        call_id = s->call_id;
    }
    TPP_LINK_TR(l, TPP_LINK_TR_ACKED, .side = sent(kind), .channel = ack->channel,
                .kind = kind, .id = named(kind, id), .call_id = call_id, .ackreq = 1u,
                .seq = ack->seq, .status = ack->status);
}

void tpp_link_trace_in(tpp_link *l, const tpp_link_rx_msg *m) {
    const uint32_t kind = m->head.kind;
    const uint32_t st = m->head.status <= 16u ? (uint32_t)m->head.status
                                              : (uint32_t)TPP_LINK_STATUS_UNKNOWN;
    TPP_LINK_TR(l, TPP_LINK_TR_IN, .side = toward(kind), .channel = m->channel,
                .kind = kind, .id = named(kind, m->head.id), .call_id = m->head.call_id,
                .ackreq = m->ackreq, .seq = m->seq,
                .status = kind == (uint32_t)TPP_LINK_KIND_REPLY ? st : 0u,
                .size = m->payload_len);
}

void tpp_link_trace_done(tpp_link *l, const tpp_link_tx_done *d) {
    uint32_t rpc = 0u;
    if (d->channel != 0u &&
        d->kind == (uint8_t)TPP_LINK_KIND_REPLY) { /* the REPLY has its final ACK: the
                                                      call is done at the callee */
        (void)tpp_link_msg_status(d->status, &rpc);
        tpp_link_trace_served(l, d->channel, d->call_id, rpc);
    } else if (d->channel != 0u &&
               ((d->kind == (uint8_t)TPP_LINK_KIND_PUBLISH && d->ackreq != 0u) ||
                d->kind > (uint8_t)TPP_LINK_KIND_CANCEL)) {
        (void)tpp_link_msg_status(d->status, &rpc);
        TPP_LINK_TR(l, TPP_LINK_TR_DONE, .side = sent(d->kind), .channel = d->channel,
                    .kind = d->kind, .id = named(d->kind, d->id), .call_id = d->call_id,
                    .ackreq = 1u, .status = rpc);
    }
}

void tpp_link_trace_lost(tpp_link *l, const tpp_link_tx_slot *s) {
    TPP_LINK_TR(l, TPP_LINK_TR_DONE, .channel = s->channel, .kind = TPP_LINK_KIND_PUBLISH,
                .id = s->id, .ackreq = 1u, .status = TPP_LINK_STATUS_UNAVAILABLE);
}

void tpp_link_trace_served(tpp_link *l, uint32_t channel, uint32_t call_id,
                           uint32_t status) {
    TPP_LINK_TR(l, TPP_LINK_TR_DONE, .side = 1u, .channel = channel,
                .kind = TPP_LINK_KIND_REQUEST, .call_id = call_id, .ackreq = 1u,
                .status = status);
}

void tpp_link_trace_loss(tpp_link *l, const tpp_link_call_in *e) {
    if (e->state == (uint8_t)TPP_LINK_CI_HANDLING ||
        e->state ==
            (uint8_t)
                TPP_LINK_CI_REPLYING) { /* a call that is served ends with the session */
        tpp_link_trace_served(l, e->channel, e->call_id,
                              (uint32_t)TPP_LINK_STATUS_UNAVAILABLE);
    }
}

void tpp_link_trace_called(tpp_link *l, const struct tpp_link_co_cb *cb,
                           uint32_t status) {
    TPP_LINK_TR(l, TPP_LINK_TR_DONE, .channel = cb->channel,
                .kind = TPP_LINK_KIND_REQUEST, .call_id = cb->call_id, .ackreq = 1u,
                .status = status, .aux = cb->retx);
}

void tpp_link_trace_handler(tpp_link *l, uint32_t code, uint32_t channel, uint32_t kind,
                            uint32_t id, uint32_t call_id, int32_t result) {
    uint32_t st = 0u;
    if (code ==
        (uint32_t)
            TPP_LINK_TR_HANDLER_END) { /* the result as its final ACK status (events.c
                                          tpp_link_ev_answer, without the counter) */
        st = result == TPP_LINK_OK              ? 0u
             : result == TPP_LINK_E_BUSY        ? 1u
             : result == TPP_LINK_E_UNKNOWN_ID  ? 3u
             : result == TPP_LINK_E_UNSUPPORTED ? 4u
             : result == TPP_LINK_E_NO_HANDLER  ? 6u
                                                : 7u;
    }
    TPP_LINK_TR(l, code, .side = toward(kind), .channel = channel, .kind = kind,
                .id = named(kind, id), .call_id = call_id, .status = st);
}

#else
/** An empty translation unit is not allowed by the compilers' pedantic mode: this
 * declaration stands in for the file when the option is off. */
typedef int tpp_link_trace_msg_c_is_empty_without_the_option;
#endif
