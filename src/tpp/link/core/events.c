/**
 * @file events.c
 * Stub of the events module: every function returns TPP_LINK_E_UNSUPPORTED until the core is written (see events.h).
 */
#include "tpp/link/core/events.h"

#include "tpp/link/core/mem.h"

int32_t tpp_link_cnt_refused(tpp_link *l, uint32_t ack_status) {
    /* TODO(core): Counts the refused status of a final ACK status 1..7 (BUSY, TOO_LARGE, UNKNOWN_ID, UNSUPPORTED... */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(ack_status);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_ev_raise(tpp_link *l, uint32_t code, int32_t arg) {
    /* TODO(core): Calls on_event(code, arg) if the application set one. */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(code);
    TPP_LINK_UNUSED(arg);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_ev_message(tpp_link *l, const tpp_link_message *m, int32_t *result) {
    /* TODO(core): Calls on_message for a delivered publish; *result is the handler's result (TPP_LINK_OK, E_BUSY... */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(m);
    TPP_LINK_UNUSED(result);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_ev_request(tpp_link *l, const tpp_link_request *r, int32_t *result) {
    /* TODO(core): Calls on_request for a delivered REQUEST; *result is the handler's result; NO_HANDLER if none is set. */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(r);
    TPP_LINK_UNUSED(result);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_ev_result(tpp_link *l, tpp_link_result_fn on_result, void *user, uint32_t call_id, uint32_t status,
                           const uint8_t *payload, uint32_t payload_len) {
    /* TODO(core): Calls an on_result (NULL is skipped) with a result built from the arguments; payload only when... */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(on_result);
    TPP_LINK_UNUSED(user);
    TPP_LINK_UNUSED(call_id);
    TPP_LINK_UNUSED(status);
    TPP_LINK_UNUSED(payload);
    TPP_LINK_UNUSED(payload_len);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_ev_request_loss(tpp_link *l, uint32_t cause) {
    /* TODO(core): Marks that the session must be lost with cause (a TPP_LINK_LOST_* value, or 0 for none). */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(cause);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_ev_take_loss(tpp_link *l, uint32_t *cause) {
    /* TODO(core): Reads and clears the pending-loss mark; *cause is the cause, NOT_FOUND when none is pending. */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(cause);
    return TPP_LINK_E_UNSUPPORTED;
}
