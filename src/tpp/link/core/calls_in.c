/**
 * @file calls_in.c
 * Stub of the calls_in module: every function returns TPP_LINK_E_UNSUPPORTED until the core is written (see calls_in.h).
 */
#include "tpp/link/core/calls_in.h"

#include "tpp/link/core/mem.h"

int32_t tpp_link_callee_admit(tpp_link *l, uint32_t channel, const tpp_link_msg_head *h, uint32_t *entry,
                              uint32_t *status) {
    /* TODO(core): Admission of a REQUEST (spec.md section 5.4 step 8): call_id already open is MALFORMED, no free... */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(channel);
    TPP_LINK_UNUSED(h);
    TPP_LINK_UNUSED(entry);
    TPP_LINK_UNUSED(status);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_callee_deliver(tpp_link *l, uint32_t entry, const tpp_link_rx_msg *m, uint32_t *status) {
    /* TODO(core): Completion of a REQUEST: the entry becomes Handling, the deadline starts, on_request runs; *status... */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(entry);
    TPP_LINK_UNUSED(m);
    TPP_LINK_UNUSED(status);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_callee_reply(tpp_link *l, uint32_t call_id, int32_t status, const uint8_t *payload, uint32_t len) {
    /* TODO(core): Answers a served call (tpp_link_reply): accepts the REPLY into a transmit slot and moves the entry... */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(call_id);
    TPP_LINK_UNUSED(status);
    TPP_LINK_UNUSED(payload);
    TPP_LINK_UNUSED(len);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_callee_cancel(tpp_link *l, uint32_t call_id) {
    /* TODO(core): A CANCEL arrived: a Handling call is freed and EV_CALL_CANCELLED raised; a Replying or unknown one... */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(call_id);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_callee_replied(tpp_link *l, const tpp_link_tx_done *d) {
    /* TODO(core): The final ACK of a REPLY arrived (or its ninth BUSY): frees the entry. */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(d);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_callee_release(tpp_link *l, uint32_t entry) {
    /* TODO(core): Frees a Reserved entry whose REQUEST was answered with an error or whose reassembly slot timed out. */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(entry);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_callee_expire(tpp_link *l) {
    /* TODO(core): Frees Handling calls whose deadline passed, raising EV_CALL_EXPIRED, and counts calls_expired. */
    TPP_LINK_UNUSED(l);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_callee_deadline(const tpp_link *l, uint32_t *when) {
    /* TODO(core): The earliest served-call deadline, in wrapping milliseconds; NOT_FOUND when none runs. */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(when);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_callee_clear(tpp_link *l) {
    /* TODO(core): Frees every entry (a session loss); a Handling call is reported to the handler as cancelled. */
    TPP_LINK_UNUSED(l);
    return TPP_LINK_E_UNSUPPORTED;
}
