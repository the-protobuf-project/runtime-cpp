// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/data/call/calls_out.c
 * The caller side of a call, part one: issuing a call (spec.md sections 6.7 and 7.4) and
 * what the REQUEST and the timers ask of the table: the time remaining for the deadline
 * field and the earliest deadline. Cancel, expiry and session loss are in
 * calls_out_end.c, REPLY and the final ACKs in calls_out_rx.c, the table helpers in
 * calls_out_tab.c.
 * @ingroup link_call */
#include "tpp/link/core/data/call/calls_out.h"

#include "tpp/link/core/data/call/calls_out_int.h"
#include "tpp/link/core/events/events.h"
#include "tpp/link/core/mem.h"
#include "tpp/link/core/data/message/messages.h"
#include "tpp/link/core/data/stream/strm.h"

#if TPP_LINK_CALLS

/// The first free entry; NOT_FOUND when the table is full, NOT_OPEN while a session loss
/// completes the open calls (no call may start then). @param l the link @return the index
/// of the entry, or an error code as above
static int32_t free_entry(const tpp_link *l) {
    int32_t found = TPP_LINK_E_NOT_FOUND;
    uint32_t i;
    for (i = 0u; i < (uint32_t)l->kept.max_calls; i++) {
        const uint8_t st = tpp_link_out_c(l, i)->state;
        if (st == (uint8_t)TPP_LINK_CO_FAILED) {
            return TPP_LINK_E_NOT_OPEN;
        }
        if (st == (uint8_t)TPP_LINK_CO_FREE && found < 0) {
            found = (int32_t)i;
        }
    }
    return found;
}

/// The next call id: the counter (0 stands for 1), skipping every id still in the table.
/// The table has a free entry, so one try is free. @param l the link @return the call id
static uint32_t next_id(const tpp_link *l) {
    uint32_t id = l->session.next_call_id;
    uint32_t t;
    for (t = 0u; t <= (uint32_t)l->kept.max_calls; t++) {
        if (id == 0u) {
            id = 1u;
        }
        if (tpp_link_co_find(l, id) < 0) {
            break;
        }
        id = (id + 1u) & 0xFFFFu;
    }
    return id;
}

int32_t tpp_link_caller_start(tpp_link *l, const tpp_link_call_args *a,
                              uint32_t *call_id) {
    tpp_link_tx_req r;
    tpp_link_call_out *e;
    uint32_t slot = 0u;
    uint32_t id;
    int32_t idx;
    int32_t rc;
    if (l == NULL || a == NULL || call_id == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    rc = tpp_link_msg_check(l, a->id, a->payload_len); /* NOT_OPEN, UNKNOWN_ID, TOO_LARGE,
                                                          NO_CODEC: before WOULD_BLOCK */
    if (rc != TPP_LINK_OK) {
        return rc;
    }
    idx = free_entry(l);
    if (idx == TPP_LINK_E_NOT_OPEN) {
        return idx;
    }
    if (idx < 0) { /* the table is full: counted like the other WOULD_BLOCK, and CAN_SEND
                      follows when an entry is free */
        tpp_link_cnt_inc(l, TPP_LINK_C_WOULD_BLOCK);
        l->session.can_send = 1u;
        return TPP_LINK_E_WOULD_BLOCK;
    }
    id = next_id(l);
    memset(&r, 0, sizeof r);
    r.payload = a->payload;
    r.payload_len = a->payload_len;
    r.id = (uint16_t)a->id; /* at most 12287: the agreed names */
    r.call_id = (uint16_t)id;
    r.channel = (uint8_t)a->channel;
    r.kind = (uint8_t)TPP_LINK_KIND_REQUEST;
    r.ackreq = 1u;
    r.call_index = (uint8_t)idx;
    rc = tpp_link_chtx_queue(l, &r, &slot); /* WOULD_BLOCK is counted there; the entry is
                                               not taken then, nor the number */
    if (rc != TPP_LINK_OK) {
        return rc;
    }
    e = tpp_link_out(l, (uint32_t)idx);
    memset(e, 0, sizeof *e);
    e->user = a->user;
    e->on_result = a->on_result;
    e->deadline = tpp_link_now(l) +
                  a->deadline_ms; /* counted from this call, not from the first packet */
    e->call_id = (uint16_t)id;
    e->id = (uint16_t)a->id;
    e->state = (uint8_t)TPP_LINK_CO_ISSUED;
    e->channel = (uint8_t)a->channel;
    e->spare[0] =
        (uint8_t)slot; /* the transmit slot of the REQUEST while it is not finished */
    tpp_link_strm_o_init(l, e);
    l->session.next_call_id = (uint16_t)(id + 1u);
    *call_id = id;
    TPP_LINK_TR(l, TPP_LINK_TR_START, .channel = a->channel,
                .kind = TPP_LINK_KIND_REQUEST, .id = a->id, .call_id = id, .ackreq = 1u,
                .size = a->payload_len, .aux = a->deadline_ms);
    return TPP_LINK_OK;
}

int32_t tpp_link_caller_request(const tpp_link *l, uint32_t index,
                                uint32_t *remaining_ms) {
    const tpp_link_call_out *e;
    uint32_t left;
    if (l == NULL || remaining_ms == NULL || index >= (uint32_t)l->kept.max_calls) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    e = tpp_link_out_c(l, index);
    if (e->state != (uint8_t)TPP_LINK_CO_ISSUED) {
        return TPP_LINK_E_NOT_FOUND;
    }
    left = e->deadline - tpp_link_now(l);
    if (left == 0u || left >= 0x80000000u) {
        left = 1u; /* due now: the timers settle it before another packet is taken; the
                      field is never 0 */
    }
    *remaining_ms = left > (uint32_t)TPP_LINK_MAX_DEADLINE_MS
                        ? (uint32_t)TPP_LINK_MAX_DEADLINE_MS
                        : left;
    return TPP_LINK_OK;
}

int32_t tpp_link_caller_deadline(const tpp_link *l, uint32_t *when) {
    int32_t rc = TPP_LINK_E_NOT_FOUND;
    uint32_t i;
    if (l == NULL || when == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    for (i = 0u; i < (uint32_t)l->kept.max_calls; i++) {
        const tpp_link_call_out *e = tpp_link_out_c(l, i);
        uint32_t t = e->deadline;
        if (e->state != (uint8_t)TPP_LINK_CO_ISSUED &&
            e->state != (uint8_t)TPP_LINK_CO_WAITING) {
            t = tpp_link_now(l); /* a call that ended but whose REQUEST is queued again
                                    after a BUSY: to be dropped now */
            if (tpp_link_co_droppable(l, i) == 0u) {
                continue;
            }
        }
        if (rc != TPP_LINK_OK || (uint32_t)(*when - t) - 1u < 0x7FFFFFFFu) {
            *when = t; /* t is strictly before *when in wrapping time */
            rc = TPP_LINK_OK;
        }
    }
    return rc;
}

#endif /* TPP_LINK_CALLS */
