// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/data/stream/strm_done.c
 * Streaming calls, part four: the end of a stream message (spec.md section 7.7, "failure
 * of a stream message at its sender", and the rows of 14.4 and 14.5), and what a cancel,
 * a deadline or a REPLY does to the stream messages of a call that are not in flight.
 * @ingroup link_stream */
#include "tpp/link/core/data/call/calls_in.h"
#include "tpp/link/core/data/call/calls_out_int.h"
#include "tpp/link/core/data/message/messages.h"
#include "tpp/link/core/data/stream/strm_int.h"

#if TPP_LINK_STREAMING

/// The final ACK of an ITEM, END or RGRANT of issued call d->call_index: an open call
/// fails with the status of section 7.5 and is cancelled; Replied is freed. @param l the
/// link @param d the end of the message
static void caller_done(tpp_link *l, const tpp_link_tx_done *d) {
    tpp_link_call_out *e;
    uint32_t rpc = 0u;
    if (d->call_index >= l->kept.max_calls) {
        return;
    }
    e = tpp_link_out(l, d->call_index);
    if (e->call_id != d->call_id) {
        return;
    }
    if (e->state == (uint8_t)TPP_LINK_CO_REPLIED) {
        tpp_link_co_free(l, d->call_index); /* any status, BUSY included: no resend */
    } else if ((e->state == (uint8_t)TPP_LINK_CO_ISSUED ||
                e->state == (uint8_t)TPP_LINK_CO_WAITING) &&
               d->status != (uint8_t)TPP_LINK_AS_OK) {
        (void)tpp_link_msg_status(d->status, &rpc);
        tpp_link_co_stop(l, d->call_index,
                         rpc); /* complete, Cancelling, and the CANCEL goes */
    } /* OK: the next message of the call may take the position; Cancelling: the CANCEL
         goes (the caller flush) */
}

int32_t tpp_link_strm_tx_done(tpp_link *l, const tpp_link_tx_done *d) {
    uint32_t rpc = 0u;
    if (tpp_link_strm_by_caller(d->kind)) {
        caller_done(l, d);
    } else if (tpp_link_strm_alive(l, d->kind, d->call_index, d->call_id) &&
               d->status != (uint8_t)TPP_LINK_AS_OK) {
        (void)tpp_link_msg_status(
            d->status, &rpc); /* an RITEM or GRANT of the callee: the application decides;
                                 the entry stays Handling */
        (void)tpp_link_ev_raise2(l, (uint32_t)TPP_LINK_EV_STREAM_FAILED,
                                 (int32_t)d->call_id, (int32_t)rpc);
    }
    return TPP_LINK_OK;
}

/// Drops the ITEM or RITEM that call index has in a transmit slot with no packet taken or
/// waiting for a BUSY resend; 1 when there is such a slot, 2 when it is in flight.
/// @param l the link @param kind ITEM or RITEM @param index the index of the call entry
/// @param call_id the id of the call @return 0 when the call has no such slot, else 1 or
/// 2 as above
static int drop_slot(tpp_link *l, uint32_t kind, uint32_t index, uint32_t call_id) {
    uint32_t i;
    for (i = 1u; i <= (uint32_t)l->kept.tx_slots; i++) {
        const tpp_link_tx_slot *s = tpp_link_txs_c(l, i);
        if (s->state != (uint8_t)TPP_LINK_TS_FREE &&
            (uint32_t)(s->kind_flags & 15u) == kind && s->call_index == index &&
            s->call_id == call_id) {
            return tpp_link_chtx_drop(l, i) == TPP_LINK_OK ? 1 : 2;
        }
    }
    return 0;
}

/// Drops the END, RGRANT or GRANT of a call on channel that was built from its entry, as
/// far as it is not in flight. @param l the link @param channel the channel of the call
/// @param kinds the kinds that may be dropped, one bit (1 << kind) each @param index the
/// index of the call entry @param call_id the id of the call @return 0 when the channel
/// holds no such message, 1 when it was dropped, 2 when it is in flight
static int drop_built(tpp_link *l, uint32_t channel, uint32_t kinds, uint32_t index,
                      uint32_t call_id) {
    const tpp_link_channel *c = tpp_link_chan_c(l, channel);
    if ((c->flags & TPP_LINK_CF_CANCEL_IN_FLIGHT) == 0u || c->spare[0] == 0u ||
        (kinds & (1u << c->spare[0])) == 0u || c->if_slot_or_call != index ||
        (c->sent_end != 0u && c->sent_end != call_id)) {
        return 0;
    }
    return tpp_link_chtx_drop_entry(l, channel) == TPP_LINK_OK ? 1 : 2;
}

int tpp_link_strm_o_stop(tpp_link *l, uint32_t index) {
    tpp_link_call_out *e = tpp_link_out(l, index);
    const uint32_t k = (1u << TPP_LINK_KIND_END) | (1u << TPP_LINK_KIND_RGRANT);
    const int a = drop_slot(l, (uint32_t)TPP_LINK_KIND_ITEM, index, e->call_id);
    const int b = drop_built(l, e->channel, k, index, e->call_id);
    e->st.flags = (uint8_t)(e->st.flags &
                            (uint8_t)~(TPP_LINK_STF_END_WAIT | TPP_LINK_STF_GRANT_WAIT));
    if (a == 1 || b == 1) {
        (void)tpp_link_caller_flush(
            l); /* the position is free: a CANCEL that waits goes first */
    }
    return a == 2 || b == 2;
}

int tpp_link_strm_i_stop(tpp_link *l, uint32_t index) {
    const tpp_link_call_in *e = tpp_link_in_c(l, index);
    const int a = drop_slot(l, (uint32_t)TPP_LINK_KIND_RITEM, index, e->call_id);
    const int b = drop_built(l, e->channel, 1u << TPP_LINK_KIND_GRANT, index, e->call_id);
    return a == 1 || b == 1;
}

#endif /* TPP_LINK_STREAMING */
