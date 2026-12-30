// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/data/call/calls_in.c
 * The callee side of a call, part one (spec.md sections 5.4 step 8, 7.3 and 14.5): the
 * entry of a REQUEST from its admission to its delivery to the handler, and the answer of
 * the application (reply). Cancel, expiry, the end of the REPLY and the session loss are
 * in calls_in_end.c.
 * @ingroup link_call */
#include "tpp/link/core/data/call/calls_in.h"

#include "tpp/link/core/events/events.h"
#include "tpp/link/core/layout.h"
#include "tpp/link/core/mem.h"
#include "tpp/link/core/data/stream/strm.h"
#include "tpp/link/core/data/trace_msg.h"

#if TPP_LINK_CALLS

int32_t tpp_link_callee_admit(tpp_link *l, uint32_t channel, const tpp_link_msg_head *h,
                              uint32_t *entry, uint32_t *status) {
    uint32_t i;
    uint32_t spare; /* the first free entry, or max_calls for none */
    tpp_link_call_in *e;
    if (l == NULL || h == NULL || entry == NULL || status == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    spare = (uint32_t)l->kept.max_calls;
    *status = (uint32_t)TPP_LINK_AS_OK;
    for (i = 0u; i < (uint32_t)l->kept.max_calls; i++) {
        const tpp_link_call_in *c = tpp_link_in_c(l, i);
        if (c->state != (uint8_t)TPP_LINK_CI_FREE &&
            (uint32_t)c->call_id == (uint32_t)h->call_id) {
            *status = (uint32_t)
                TPP_LINK_AS_MALFORMED; /* open already: reserved, Handling or Replying */
            return TPP_LINK_OK;
        }
        if (c->state == (uint8_t)TPP_LINK_CI_FREE &&
            spare == (uint32_t)l->kept.max_calls) {
            spare = i;
        }
    }
    if (spare == (uint32_t)l->kept.max_calls) {
        *status = (uint32_t)TPP_LINK_AS_BUSY;
        return TPP_LINK_OK;
    }
    e = tpp_link_in(l, spare);
    e->deadline = h->deadline_ms; /* the REQUEST's field; it becomes an absolute timer at
                                     delivery */
    e->call_id = h->call_id;
    e->state = (uint8_t)TPP_LINK_CI_RESERVED;
    e->channel = (uint8_t)channel;
    tpp_link_strm_i_init(l, e);
    *entry = spare;
    return TPP_LINK_OK;
}

int32_t tpp_link_callee_deliver(tpp_link *l, uint32_t entry, const tpp_link_rx_msg *m,
                                uint32_t *status) {
    tpp_link_call_in *e;
    tpp_link_request r;
    int32_t result = TPP_LINK_E_NO_HANDLER;
    uint16_t call_id;
    if (l == NULL || m == NULL || status == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    *status = (uint32_t)TPP_LINK_AS_OK;
    if (entry >= (uint32_t)l->kept.max_calls ||
        tpp_link_in_c(l, entry)->state != (uint8_t)TPP_LINK_CI_RESERVED) {
        return TPP_LINK_E_NOT_FOUND;
    }
    e = tpp_link_in(l, entry);
    call_id = e->call_id;
    e->state = (uint8_t)TPP_LINK_CI_HANDLING;
    e->deadline =
        tpp_link_now(l) +
        m->head
            .deadline_ms; /* the callee counts from the delivery (spec.md section 7.4) */
    memset(&r, 0, sizeof r);
    r.payload = m->payload;
    r.payload_len = m->payload_len;
    r.channel = m->channel;
    r.id = m->head.id;
    r.call_id = call_id;
    r.deadline_ms = m->head.deadline_ms;
    TPP_LINK_TR_HDL(l, TPP_LINK_TR_HANDLER_BEGIN, r.channel, TPP_LINK_KIND_REQUEST, r.id,
                    call_id, 0);
    (void)tpp_link_ev_request(l, &r, &result);
    TPP_LINK_TR_HDL(l, TPP_LINK_TR_HANDLER_END, r.channel, TPP_LINK_KIND_REQUEST, r.id,
                    call_id, result);
    if (e->state == (uint8_t)TPP_LINK_CI_REPLYING &&
        e->call_id == call_id) { /* reply() was accepted inside the handler: its result is
                                    ignored */
        if (result != TPP_LINK_OK) {
            tpp_link_cnt_inc(l, TPP_LINK_C_HANDLER_BAD_RESULT);
        }
        return TPP_LINK_OK;
    }
    (void)tpp_link_ev_answer(l, result, status);
    if (*status != (uint32_t)TPP_LINK_AS_OK) {
        memset(e, 0, sizeof *e); /* the handler refused: the entry is freed (spec.md
                                    section 7.3) */
    }
    return TPP_LINK_OK;
}

int32_t tpp_link_callee_release(tpp_link *l, uint32_t entry) {
    if (l == NULL || entry >= (uint32_t)l->kept.max_calls) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (tpp_link_in_c(l, entry)->state != (uint8_t)TPP_LINK_CI_RESERVED) {
        return TPP_LINK_E_NOT_FOUND;
    }
    memset(tpp_link_in(l, entry), 0, sizeof(tpp_link_call_in));
    return TPP_LINK_OK;
}

/// The local rejections of a reply after "no such call", in the order of spec.md
/// section 6.7 (there is no id to check). @param l the link @param len the bytes of the
/// payload @return TPP_LINK_OK, NOT_OPEN, TOO_LARGE or NO_CODEC
static int32_t reply_check(const tpp_link *l, uint32_t len) {
    uint32_t limit = (uint32_t)l->kept.max_message;
    if (l->session.state != (uint8_t)TPP_LINK_STATE_OPEN) {
        return TPP_LINK_E_NOT_OPEN;
    }
    if (l->session.peer_max_message != 0u &&
        (uint32_t)l->session.peer_max_message < limit) {
        limit = l->session.peer_max_message;
    }
    if (len > limit) {
        return TPP_LINK_E_TOO_LARGE;
    }
    return (l->session.tx_codec < 0 && len > 0u) ? TPP_LINK_E_NO_CODEC : TPP_LINK_OK;
}

int32_t tpp_link_callee_reply(tpp_link *l, uint32_t call_id, int32_t status,
                              const uint8_t *payload, uint32_t len) {
    tpp_link_tx_req r;
    uint32_t i;
    uint32_t slot = 0u;
    int32_t rc;
    if (l == NULL || status < 0 || status > 16 || (payload == NULL && len > 0u)) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    for (i = 0u; i < (uint32_t)l->kept.max_calls; i++) {
        const tpp_link_call_in *c = tpp_link_in_c(l, i);
        if (c->state == (uint8_t)TPP_LINK_CI_HANDLING &&
            (uint32_t)c->call_id == call_id) {
            break;
        }
    }
    if (i >= (uint32_t)l->kept.max_calls) {
        return TPP_LINK_E_NOT_FOUND; /* never served, freed by a CANCEL or the deadline,
                                        or already answered */
    }
    rc = reply_check(l, len);
    if (rc != TPP_LINK_OK) {
        return rc;
    }
    memset(&r, 0, sizeof r);
    r.payload = payload;
    r.payload_len = len;
    r.call_id = (uint16_t)call_id;
    r.channel = tpp_link_in_c(l, i)->channel;
    r.kind = (uint8_t)TPP_LINK_KIND_REPLY;
    r.ackreq = 1u;
    r.status = (uint8_t)status;
    rc = tpp_link_chtx_queue(
        l, &r, &slot); /* WOULD_BLOCK is counted there; the entry stays Handling */
    if (rc == TPP_LINK_OK) {
        tpp_link_in(l, i)->state = (uint8_t)TPP_LINK_CI_REPLYING;
        TPP_LINK_TR(l, TPP_LINK_TR_REPLY_QUEUED, .side = 1u, .channel = r.channel,
                    .kind = TPP_LINK_KIND_REPLY, .call_id = call_id, .ackreq = 1u,
                    .status = (uint32_t)status, .size = len);
    }
    return rc;
}

#endif /* TPP_LINK_CALLS */
