// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/src/tpp/link/core/events/events.c
 * Events and counters: the only place that calls an application callback, each inside the in-callback guard (the SF_IN_CALLBACK flag), so receive,
 * tick and the like answer BAD_STATE from inside one. Also the pending-loss mark.
 * @ingroup link_events */
#include "tpp/link/core/events/events.h"

#include "tpp/link/core/mem.h"

/** Sets the in-callback flag; returns what it was, for guard_leave. @param l the link @return the flag before, 0 or TPP_LINK_SF_IN_CALLBACK */
static uint8_t guard_enter(tpp_link *l) {
    uint8_t prev = (uint8_t)(l->session.flags & TPP_LINK_SF_IN_CALLBACK);
    l->session.flags = (uint8_t)(l->session.flags | TPP_LINK_SF_IN_CALLBACK);
    return prev;
}

/** Puts the in-callback flag back to what guard_enter returned. @param l the link @param prev what guard_enter returned */
static void guard_leave(tpp_link *l, uint8_t prev) {
    l->session.flags = (uint8_t)((l->session.flags & (uint8_t)~TPP_LINK_SF_IN_CALLBACK) | prev);
}

int32_t tpp_link_cnt_refused(tpp_link *l, uint32_t ack_status) {
    static const uint8_t ids[8] = {0u,
                                   TPP_LINK_C_REFUSED_BUSY,
                                   TPP_LINK_C_REFUSED_TOO_LARGE,
                                   TPP_LINK_C_REFUSED_UNKNOWN_ID,
                                   TPP_LINK_C_REFUSED_UNSUPPORTED,
                                   TPP_LINK_C_REFUSED_NOT_OPEN,
                                   TPP_LINK_C_REFUSED_NO_HANDLER,
                                   TPP_LINK_C_REFUSED_MALFORMED};
    if (TPP_LINK_SECURITY && ack_status == 8u) {
        tpp_link_cnt_inc(l, TPP_LINK_C_AUTH);
        return TPP_LINK_OK;
    } /* AUTH: counted by that name (3.6) */
    if (ack_status < 1u || ack_status > 7u) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    tpp_link_cnt_inc(l, ids[ack_status]);
    return TPP_LINK_OK;
}

/** Calls on_event(code, arg, arg2) if the application set one, inside the in-callback guard. File-local in a build without streaming: only a build with streaming raises an event with a second argument, and its one caller, tpp_link_ev_raise, passes 0. Its parameters and its result are those of the declaration in events.h, which a build with streaming has. */
#if !TPP_LINK_STREAMING
static
#endif
    int32_t tpp_link_ev_raise2(tpp_link *l, uint32_t code, int32_t arg, int32_t arg2) {
    tpp_link_event e;
    uint8_t prev;
    if (l->kept.on_event == NULL) {
        return TPP_LINK_OK;
    }
    memset(&e, 0, sizeof e);
    e.struct_size = TPP_LINK_SIZE(tpp_link_event);
    e.abi_version = TPP_LINK_ABI_VERSION;
    e.link = l;
    e.code = code;
    e.arg = arg;
    if (TPP_LINK_STREAMING) {
        e.arg2 = arg2;
    } /* 0 from the memset otherwise: only streaming raises an event with a second argument */
    prev = guard_enter(l);
    l->kept.on_event(l->kept.user, &e);
    guard_leave(l, prev);
    return TPP_LINK_OK;
}

int32_t tpp_link_ev_raise(tpp_link *l, uint32_t code, int32_t arg) {
    return tpp_link_ev_raise2(l, code, arg, 0);
}

#if TPP_LINK_STREAMING
int32_t tpp_link_ev_item(tpp_link *l, uint32_t callee, const tpp_link_item *it, int32_t *result) {
    int32_t (*handler)(void *user, const tpp_link_item *it) = callee != 0u ? l->kept.on_item : l->kept.on_ritem;
    tpp_link_item copy;
    uint8_t prev;
    if (it == NULL || result == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    *result = TPP_LINK_E_NO_HANDLER;
    if (handler == NULL) {
        return TPP_LINK_OK;
    }
    copy = *it;
    copy.struct_size = TPP_LINK_SIZE(tpp_link_item);
    copy.abi_version = TPP_LINK_ABI_VERSION;
    copy.link = l;
    prev = guard_enter(l);
    *result = handler(l->kept.user, &copy);
    guard_leave(l, prev);
    return TPP_LINK_OK;
}
#endif /* TPP_LINK_STREAMING */

int32_t tpp_link_ev_message(tpp_link *l, const tpp_link_message *m, int32_t *result) {
    tpp_link_message copy;
    uint8_t prev;
    if (m == NULL || result == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (l->kept.on_message == NULL) {
        *result = TPP_LINK_E_NO_HANDLER;
        return TPP_LINK_OK;
    }
    copy = *m;
    copy.struct_size = TPP_LINK_SIZE(tpp_link_message);
    copy.abi_version = TPP_LINK_ABI_VERSION;
    copy.link = l;
    prev = guard_enter(l);
    *result = l->kept.on_message(l->kept.user, &copy);
    guard_leave(l, prev);
    return TPP_LINK_OK;
}

int32_t tpp_link_ev_answer(tpp_link *l, int32_t result, uint32_t *status) {
    if (status == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    switch (result) { /* the final ACK statuses of spec.md section 3.3 (packet.h names them; this module sits below it): */
        case TPP_LINK_OK:
            *status = 0u;
            break; /* OK */
        case TPP_LINK_E_BUSY:
            *status = 1u;
            break; /* BUSY */
        case TPP_LINK_E_UNKNOWN_ID:
            *status = 3u;
            break; /* UNKNOWN_ID */
        case TPP_LINK_E_UNSUPPORTED:
            *status = 4u;
            break; /* UNSUPPORTED */
        case TPP_LINK_E_NO_HANDLER:
            *status = 6u;
            break; /* NO_HANDLER */
        case TPP_LINK_E_INVALID_ARGUMENT:
            *status = 7u;
            break; /* MALFORMED: the C API has one code for it (api.md section 6.1) */
        default:
            *status = 7u; /* MALFORMED: a result Link cannot use is answered so and counted */
            tpp_link_cnt_inc(l, TPP_LINK_C_HANDLER_BAD_RESULT);
            break;
    }
    return TPP_LINK_OK;
}

int32_t tpp_link_ev_request(tpp_link *l, const tpp_link_request *r, int32_t *result) {
    tpp_link_request copy;
    uint8_t prev;
    if (r == NULL || result == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (l->kept.on_request == NULL) {
        *result = TPP_LINK_E_NO_HANDLER;
        return TPP_LINK_OK;
    }
    copy = *r;
    copy.struct_size = TPP_LINK_SIZE(tpp_link_request);
    copy.abi_version = TPP_LINK_ABI_VERSION;
    copy.link = l;
    prev = guard_enter(l);
    *result = l->kept.on_request(l->kept.user, &copy);
    guard_leave(l, prev);
    return TPP_LINK_OK;
}

int32_t tpp_link_ev_result(tpp_link *l, tpp_link_result_fn on_result, void *user, uint32_t call_id, uint32_t status, const uint8_t *payload,
                           uint32_t payload_len) {
    tpp_link_result r;
    uint8_t prev;
    if (on_result == NULL) {
        return TPP_LINK_OK;
    }
    memset(&r, 0, sizeof r);
    r.struct_size = TPP_LINK_SIZE(tpp_link_result);
    r.abi_version = TPP_LINK_ABI_VERSION;
    r.link = l;
    r.call_id = call_id;
    r.status = status;
    if (payload != NULL) { /* the response (status 0) or the optional error detail of a REPLY (spec.md section 7.1) */
        r.payload = payload;
        r.payload_len = payload_len;
    }
    prev = guard_enter(l);
    on_result(user, &r);
    guard_leave(l, prev);
    return TPP_LINK_OK;
}

int32_t tpp_link_ev_nonce(tpp_link *l, uint32_t *nonce) {
    uint8_t prev;
    if (nonce == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    *nonce = 0u;
    if (l->kept.nonce == NULL) {
        return TPP_LINK_E_NOT_FOUND;
    }
    prev = guard_enter(l);
    *nonce = l->kept.nonce(l->kept.user);
    guard_leave(l, prev);
    return TPP_LINK_OK;
}

int32_t tpp_link_ev_request_loss(tpp_link *l, uint32_t cause) {
    if ((l->session.flags2 & TPP_LINK_SF2_LOST_PENDING) == 0u) { /* the first cause stands */
        l->session.loss_cause = (uint8_t)(cause > 255u ? 255u : cause);
        l->session.flags2 = (uint8_t)(l->session.flags2 | TPP_LINK_SF2_LOST_PENDING);
    }
    return TPP_LINK_OK;
}

int32_t tpp_link_ev_take_loss(tpp_link *l, uint32_t *cause) {
    if (cause == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if ((l->session.flags2 & TPP_LINK_SF2_LOST_PENDING) == 0u) {
        return TPP_LINK_E_NOT_FOUND;
    }
    *cause = l->session.loss_cause;
    l->session.flags2 = (uint8_t)(l->session.flags2 & (uint8_t)~TPP_LINK_SF2_LOST_PENDING);
    return TPP_LINK_OK;
}
