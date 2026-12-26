/**
 * @file calls_out.c
 * Stub of the calls_out module: every function returns TPP_LINK_E_UNSUPPORTED until the core is written (see calls_out.h).
 */
#include "tpp/link/core/calls_out.h"

#include "tpp/link/core/mem.h"

int32_t tpp_link_caller_start(tpp_link *l, const tpp_link_call_args *a, uint32_t *call_id) {
    /* TODO(core): Issues a call: takes an entry (WOULD_BLOCK when the table is full), numbers it (u16 counter from 1... */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(a);
    TPP_LINK_UNUSED(call_id);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_caller_cancel(tpp_link *l, uint32_t call_id) {
    /* TODO(core): Completes the call with CANCELLED and marks it Cancelling (spec.md section 14.4); NOT_FOUND as in... */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(call_id);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_caller_reply(tpp_link *l, const tpp_link_rx_msg *m, uint32_t *status) {
    /* TODO(core): A REPLY arrived (completion of a REPLY message): completes the call, or drops it and answers OK... */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(m);
    TPP_LINK_UNUSED(status);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_caller_acked(tpp_link *l, const tpp_link_tx_done *d) {
    /* TODO(core): The final ACK of a REQUEST or a CANCEL of an issued call arrived (or the REQUEST ended): the table... */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(d);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_caller_request(const tpp_link *l, uint32_t index, uint32_t *remaining_ms) {
    /* TODO(core): The time remaining of issued call index, 1..2097151 ms, for the deadline field of a REQUEST built... */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(index);
    TPP_LINK_UNUSED(remaining_ms);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_caller_expire(tpp_link *l) {
    /* TODO(core): Completes calls whose deadline passed with DEADLINE_EXCEEDED and counts calls_expired. */
    TPP_LINK_UNUSED(l);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_caller_deadline(const tpp_link *l, uint32_t *when) {
    /* TODO(core): The earliest call deadline, in wrapping milliseconds; NOT_FOUND when no call is open. */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(when);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_caller_clear(tpp_link *l) {
    /* TODO(core): Completes every open call with UNAVAILABLE and frees the table (a session loss). */
    TPP_LINK_UNUSED(l);
    return TPP_LINK_E_UNSUPPORTED;
}
