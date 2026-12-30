// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/events/trace.c
 * The hook of call tracing (trace.h): the event on the stack, the mask, the number, the
 * in-callback guard. Empty without TPP_LINK_TRACE.
 * @ingroup link_events */
#include "tpp/link/core/events/trace.h"

#include "tpp/link/core/events/events.h"
#include "tpp/link/core/mem.h"

#if TPP_LINK_TRACE
/** The group of an event for the mask: the session, the packets, and for the rest the
 * kind of the message (the kinds 0 to 3 are calls, the others items). @param code the
 * TPP_LINK_TR_* code @param kind the kind nibble of the message @return the
 * TPP_LINK_TRACE_* group bit */
static uint32_t group_of(uint32_t code, uint32_t kind) {
    if (code == (uint32_t)TPP_LINK_TR_SESSION_OPEN ||
        code == (uint32_t)TPP_LINK_TR_SESSION_LOST) {
        return (uint32_t)TPP_LINK_TRACE_SESSION;
    }
    if (code >= (uint32_t)TPP_LINK_TR_PKT_OUT) {
        return (uint32_t)TPP_LINK_TRACE_PACKETS;
    }
    return kind <= 3u ? (uint32_t)TPP_LINK_TRACE_CALLS : (uint32_t)TPP_LINK_TRACE_ITEMS;
}

void tpp_link_trace_keep(tpp_link *l, uint32_t on) {
    l->kept.trace_my = on != 0u ? l->session.my_nonce : 0u;
    l->kept.trace_peer = on != 0u ? l->session.peer_nonce : 0u;
    l->kept.trace_flags = (uint8_t)((l->kept.trace_flags & TPP_LINK_TRF_IN_HOOK) |
                                    (on != 0u ? TPP_LINK_TRF_KEEP : 0u));
}

void tpp_link_trace_emit(tpp_link *l, uint32_t code, const tpp_link_tr_args *a) {
    tpp_link_trace e;
    uint8_t prev;
    if (l->kept.on_trace == NULL ||
        (l->kept.trace_mask & group_of(code, a->kind)) == 0u) {
        return;
    }
    memset(&e, 0, sizeof e);
    e.struct_size = (uint32_t)sizeof e;
    e.abi_version = TPP_LINK_ABI_VERSION;
    e.link = l;
    e.now_ms = ((uint64_t)l->session.now_hi << 32) | l->session.now_lo;
    e.n = ++l->kept.trace_n;
    e.code = code;
    e.my_nonce = (l->kept.trace_flags & TPP_LINK_TRF_KEEP) != 0u ? l->kept.trace_my
                                                                 : l->session.my_nonce;
    e.peer_nonce = (l->kept.trace_flags & TPP_LINK_TRF_KEEP) != 0u
                       ? l->kept.trace_peer
                       : l->session.peer_nonce;
    e.side = a->side;
    e.channel = a->channel;
    e.kind = a->kind;
    e.id = a->id;
    e.call_id = a->call_id;
    e.seq = a->seq;
    e.ackreq = a->ackreq;
    e.status = a->status;
    e.size = a->size;
    e.aux = a->aux;
    e.ptype = a->ptype;
    e.pflags = a->pflags;
    prev = (uint8_t)(l->session.flags & TPP_LINK_SF_IN_CALLBACK);
    l->session.flags = (uint8_t)(l->session.flags | TPP_LINK_SF_IN_CALLBACK);
    l->kept.trace_flags = (uint8_t)(l->kept.trace_flags | TPP_LINK_TRF_IN_HOOK);
    l->kept.on_trace(l->kept.trace_user, &e);
    l->kept.trace_flags = (uint8_t)(l->kept.trace_flags & (uint8_t)~TPP_LINK_TRF_IN_HOOK);
    l->session.flags =
        (uint8_t)((l->session.flags & (uint8_t)~TPP_LINK_SF_IN_CALLBACK) | prev);
}

/** The counters that count a dropped unit: BAD_FORMAT to PROTOCOL (spec.md section 3.6),
 * and with security PLAIN, NO_KEYS, REPLAY and AUTH. @param id the counter id @return 1
 * when it counts a dropped unit, else 0 */
static int is_drop(uint32_t id) {
    return (id >= (uint32_t)TPP_LINK_C_BAD_FORMAT &&
            id <= (uint32_t)TPP_LINK_C_PROTOCOL) ||
           (id >= (uint32_t)TPP_LINK_C_PLAIN && id <= (uint32_t)TPP_LINK_C_AUTH);
}

void tpp_link_cnt_inc(tpp_link *l, uint32_t id) {
#if TPP_LINK_COUNTERS
    if (id < (uint32_t)TPP_LINK_COUNTER_N + (TPP_LINK_SECURITY ? 4u : 0u)) {
        l->counters[id] += 1u;
    }
#endif
    if (l->kept.on_trace != NULL && is_drop(id)) {
        TPP_LINK_TR(l, TPP_LINK_TR_PKT_DROP, .size = l->kept.trace_unit, .aux = id,
                    .ptype = (l->kept.trace_ctl >> 4) & 3u,
                    .pflags = l->kept.trace_ctl & 15u);
    }
}
#else
/** An empty translation unit is not allowed by the compilers' pedantic mode: this
 * declaration stands in for the file when the option is off. */
typedef int tpp_link_trace_c_is_empty_without_the_option;
#endif
