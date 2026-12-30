// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/data/call/calls_off.c
 * Stands in for the six calls_*.c files when the build option TPP_LINK_CALLS is 0
 * (state.h): the same internal functions, doing nothing. No call is ever issued or served
 * then. tpp_link_call, tpp_link_cancel and tpp_link_reply answer UNSUPPORTED; a REQUEST
 * that arrives is answered UNSUPPORTED at its admission (the rule of spec.md section 5.4
 * step 4 for an unimplemented kind; not specified for this case); a REPLY and a CANCEL
 * find no call, which the table of kinds (section 7.1) already answers OK. With
 * TPP_LINK_CALLS 1 (the default) this file is empty.
 * @ingroup link_call */
#include "tpp/link/core/data/call/calls_in.h"
#include "tpp/link/core/data/call/calls_out.h"
#include "tpp/link/core/mem.h"
#include "tpp/link/core/packet/packet.h"

#if !TPP_LINK_CALLS

int32_t tpp_link_caller_start(tpp_link *l, const tpp_link_call_args *a,
                              uint32_t *call_id) {
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(a);
    TPP_LINK_UNUSED(call_id);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_caller_cancel(tpp_link *l, uint32_t call_id) {
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(call_id);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_callee_reply(tpp_link *l, uint32_t call_id, int32_t status,
                              const uint8_t *payload, uint32_t len) {
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(call_id);
    TPP_LINK_UNUSED(status);
    TPP_LINK_UNUSED(payload);
    TPP_LINK_UNUSED(len);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_callee_admit(tpp_link *l, uint32_t channel, const tpp_link_msg_head *h,
                              uint32_t *entry, uint32_t *status) {
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(channel);
    TPP_LINK_UNUSED(h);
    TPP_LINK_UNUSED(entry);
    if (status == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    *status = (uint32_t)TPP_LINK_AS_UNSUPPORTED;
    return TPP_LINK_OK;
}

int32_t tpp_link_callee_deliver(tpp_link *l, uint32_t entry, const tpp_link_rx_msg *m,
                                uint32_t *status) {
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(entry);
    TPP_LINK_UNUSED(m);
    TPP_LINK_UNUSED(status);
    return TPP_LINK_E_NOT_FOUND; /* no entry is ever Reserved */
}

int32_t tpp_link_callee_release(tpp_link *l, uint32_t entry) {
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(entry);
    return TPP_LINK_E_NOT_FOUND;
}

int32_t tpp_link_caller_request(const tpp_link *l, uint32_t index,
                                uint32_t *remaining_ms) {
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(index);
    TPP_LINK_UNUSED(remaining_ms);
    return TPP_LINK_E_NOT_FOUND; /* no call is Issued */
}

int32_t tpp_link_caller_deadline(const tpp_link *l, uint32_t *when) {
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(when);
    return TPP_LINK_E_NOT_FOUND; /* no timer runs */
}

int32_t tpp_link_callee_deadline(const tpp_link *l, uint32_t *when) {
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(when);
    return TPP_LINK_E_NOT_FOUND;
}

int32_t tpp_link_caller_reply(tpp_link *l, const tpp_link_rx_msg *m, uint32_t *status) {
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(m);
    TPP_LINK_UNUSED(status);
    return TPP_LINK_OK; /* a REPLY that matches no open call is dropped (spec.md
                           section 7.4) */
}

int32_t tpp_link_callee_cancel(tpp_link *l, uint32_t call_id) {
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(call_id);
    return TPP_LINK_OK; /* a CANCEL with no call there has no effect (spec.md section 7.4)
                         */
}

int32_t tpp_link_caller_acked(tpp_link *l, const tpp_link_tx_done *d) {
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(d);
    return TPP_LINK_OK;
}

int32_t tpp_link_callee_replied(tpp_link *l, const tpp_link_tx_done *d) {
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(d);
    return TPP_LINK_OK;
}

int32_t tpp_link_caller_expire(tpp_link *l) {
    TPP_LINK_UNUSED(l);
    return TPP_LINK_OK;
}

int32_t tpp_link_caller_settle(tpp_link *l) {
    TPP_LINK_UNUSED(l);
    return TPP_LINK_OK;
}

int32_t tpp_link_caller_flush(tpp_link *l) {
    TPP_LINK_UNUSED(l);
    return TPP_LINK_OK;
}

int32_t tpp_link_caller_clear(tpp_link *l) {
    TPP_LINK_UNUSED(l);
    return TPP_LINK_OK;
}

int32_t tpp_link_caller_fail(tpp_link *l) {
    TPP_LINK_UNUSED(l);
    return TPP_LINK_OK;
}

int32_t tpp_link_callee_expire(tpp_link *l) {
    TPP_LINK_UNUSED(l);
    return TPP_LINK_OK;
}

int32_t tpp_link_callee_clear(tpp_link *l) {
    TPP_LINK_UNUSED(l);
    return TPP_LINK_OK;
}

#endif /* !TPP_LINK_CALLS */
