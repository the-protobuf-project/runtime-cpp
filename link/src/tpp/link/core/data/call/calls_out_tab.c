// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/data/call/calls_out_tab.c
 * The table of issued calls (spec.md section 14.4): search, completion and the common end
 * of a call by cancel or deadline. The callback of a call is taken out of its entry
 * before the table changes and run after it is consistent again, so that it may call back
 * into the link.
 * @ingroup link_call */
#include "tpp/link/core/data/call/calls_out_int.h"

#include "tpp/link/core/data/channel/chan_tx.h"
#include "tpp/link/core/events/events.h"
#include "tpp/link/core/mem.h"
#include "tpp/link/core/data/stream/strm.h"

#if TPP_LINK_CALLS

int32_t tpp_link_co_find(const tpp_link *l, uint32_t call_id) {
    uint32_t i;
    for (i = 0u; i < (uint32_t)l->kept.max_calls; i++) {
        const tpp_link_call_out *e = tpp_link_out_c(l, i);
        if (e->state != (uint8_t)TPP_LINK_CO_FREE && (uint32_t)e->call_id == call_id) {
            return (int32_t)i;
        }
    }
    return TPP_LINK_E_NOT_FOUND;
}

uint32_t tpp_link_co_droppable(const tpp_link *l, uint32_t index) {
    const tpp_link_call_out *e = tpp_link_out_c(l, index);
    const uint32_t slot = e->spare[0];
    const tpp_link_tx_slot *s;
    if ((e->state != (uint8_t)TPP_LINK_CO_ISSUED &&
         e->state != (uint8_t)TPP_LINK_CO_REPLIED &&
         e->state != (uint8_t)TPP_LINK_CO_CANCELLING) ||
        slot == 0u || slot > (uint32_t)l->kept.tx_slots) {
        return 0u;
    }
    s = tpp_link_txs_c(l, slot);
    if ((s->state == (uint8_t)TPP_LINK_TS_QUEUED ||
         s->state == (uint8_t)TPP_LINK_TS_BUSY_WAIT) &&
        s->call_index == index && s->call_id == e->call_id &&
        (s->kind_flags & 15u) == (uint32_t)TPP_LINK_KIND_REQUEST) {
        return slot;
    }
    return 0u;
}

void tpp_link_co_free(tpp_link *l, uint32_t index) {
    memset(tpp_link_out(l, index), 0, sizeof(tpp_link_call_out));
}

void tpp_link_co_take(tpp_link *l, uint32_t index, tpp_link_co_cb *cb) {
    tpp_link_call_out *e = tpp_link_out(l, index);
    cb->user = e->user;
    cb->on_result = e->on_result;
    cb->call_id = e->call_id;
#if TPP_LINK_TRACE
    cb->channel = e->channel;
    cb->retx = (uint8_t)(e->spare[1] >> TPP_LINK_COF_RETX_SHIFT);
#endif
    e->user = NULL;
    e->on_result = NULL;
}

void tpp_link_co_stop(tpp_link *l, uint32_t index, uint32_t status) {
    tpp_link_call_out *e = tpp_link_out(l, index);
    const uint32_t slot =
        e->state == (uint8_t)TPP_LINK_CO_ISSUED ? tpp_link_co_droppable(l, index) : 0u;
    const uint32_t channel = e->channel;
    const uint8_t was = e->state;
    tpp_link_co_cb cb;
    int freed = 0;
    tpp_link_co_take(l, index, &cb);
    if (slot != 0u &&
        tpp_link_chtx_drop(l, slot) ==
            TPP_LINK_OK) { /* never taken, or waiting for a BUSY resend: no CANCEL */
        tpp_link_co_free(l, index);
        freed = 1;
        (void)tpp_link_caller_flush(
            l); /* the position of the channel is free: a CANCEL that waited for it goes
                   now (spec.md section 7.4) */
    } else {
        e->state = (uint8_t)TPP_LINK_CO_CANCELLING;
        if (was == (uint8_t)TPP_LINK_CO_WAITING) {
            e->spare[1] =
                (uint8_t)(e->spare[1] |
                          (uint8_t)TPP_LINK_COF_REQ_DONE); /* the REQUEST already has its
                                                              final ACK OK */
            (void)tpp_link_strm_o_stop(
                l, index); /* its stream messages that are not in flight are dropped
                              (spec.md section 7.7); one in flight ends by its ACK */
            (void)tpp_link_caller_flush(l);
        }
    }
    tpp_link_co_fire(l, &cb, status, NULL, 0u);
    if (freed != 0) {
        (void)tpp_link_chtx_notify(
            l, channel); /* the completion first, then CAN_SEND (spec.md section 6.7) */
    }
}

#endif /* TPP_LINK_CALLS */
