// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/events/events.c
 * Events and counters: the only place that calls an application callback, each inside the
 * in-callback guard (the SF_IN_CALLBACK flag), so receive, tick and the like answer
 * BAD_STATE from inside one. The refused counts, the ACK status of a handler's result and
 * the pending-loss mark are in answer.c.
 * @ingroup link_events */
#include "tpp/link/core/events/events.h"

#include "tpp/link/core/mem.h"

/** Sets the in-callback flag; returns what it was, for guard_leave. @param l the link
 * @return the flag before, 0 or TPP_LINK_SF_IN_CALLBACK */
static uint8_t guard_enter(tpp_link *l) {
    uint8_t prev = (uint8_t)(l->session.flags & TPP_LINK_SF_IN_CALLBACK);
    l->session.flags = (uint8_t)(l->session.flags | TPP_LINK_SF_IN_CALLBACK);
    return prev;
}

/** Puts the in-callback flag back to what guard_enter returned. @param l the link
 * @param prev what guard_enter returned */
static void guard_leave(tpp_link *l, uint8_t prev) {
    l->session.flags =
        (uint8_t)((l->session.flags & (uint8_t)~TPP_LINK_SF_IN_CALLBACK) | prev);
}

/** Calls on_event(code, arg, arg2) if the application set one, inside the in-callback
 * guard. File-local in a build without streaming: only a build with streaming raises an
 * event with a second argument, and its one caller, tpp_link_ev_raise, passes 0. Its
 * parameters and its result are those of the declaration in events.h, which a build with
 * streaming has. */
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
    } /* 0 from the memset otherwise: only streaming raises an event with a second
         argument */
    prev = guard_enter(l);
    l->kept.on_event(l->kept.user, &e);
    guard_leave(l, prev);
    return TPP_LINK_OK;
}

int32_t tpp_link_ev_raise(tpp_link *l, uint32_t code, int32_t arg) {
    return tpp_link_ev_raise2(l, code, arg, 0);
}

#if TPP_LINK_STREAMING
int32_t tpp_link_ev_item(tpp_link *l, uint32_t callee, const tpp_link_item *it,
                         int32_t *result) {
    int32_t (*handler)(void *user, const tpp_link_item *it) =
        callee != 0u ? l->kept.on_item : l->kept.on_ritem;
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

int32_t tpp_link_ev_result(tpp_link *l, tpp_link_result_fn on_result, void *user,
                           uint32_t call_id, uint32_t status, const uint8_t *payload,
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
    if (payload != NULL) { /* the response (status 0) or the optional error detail of a
                              REPLY (spec.md section 7.1) */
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
