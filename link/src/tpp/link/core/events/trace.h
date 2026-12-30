// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/events/trace.h
 * Call tracing inside the core (docs/tracing.md; the public event is tpp/link/trace.h). A
 * site is TPP_LINK_TR(l, code, .field = value, ...): with TPP_LINK_TRACE 0 it is
 * ((void)0), so no argument is evaluated or compiled, and nothing exists only for a site
 * (the build is -Werror: a variable made for a site would be unused with the option off).
 * With the option on it builds the event on the stack and calls config.on_trace if the
 * group of the event is in the mask, inside the in-callback guard.
 * @ingroup link_events */
#ifndef TPP_LINK_CORE_TRACE_H_
#define TPP_LINK_CORE_TRACE_H_

#include <stdint.h>

#include "tpp/link.h"
#include "tpp/link/core/state.h"

#ifdef __cplusplus
extern "C" {
#endif

#if TPP_LINK_TRACE
/** Bits of tpp_link_kept.trace_flags. */
enum {
    /// the nonces of the session that ends are kept for the events of its loss
    TPP_LINK_TRF_KEEP = 1,
    TPP_LINK_TRF_IN_HOOK = 2 /**< the hook is running: every entry point answers
                                BAD_STATE, even those a callback may call (api_cfg.c) */
};

/** The fields of one event that a site knows; a field it does not name is 0. The code is
 * the argument of the macro; the time, the nonces and the number are the core's. */
typedef struct tpp_link_tr_args {
    /** @{ */ uint32_t side, channel, kind, id, call_id, seq, ackreq, status, size, aux,
        ptype, pflags;
    /**< the fields of the same names of tpp_link_trace */ /** @} */
} tpp_link_tr_args;

/** Builds the event of code from a and calls the hook when it is set and the group of the
 * event is in the mask; the number counts only the events that pass. @param l the link
 * @param code the TPP_LINK_TR_* code @param a the fields the site knows */
void tpp_link_trace_emit(tpp_link *l, uint32_t code, const tpp_link_tr_args *a);

/** With on 1, keeps the nonces of the session so that the events of its loss carry them
 * (session_lose renews them before the completions run); with 0 forgets them. @param l
 * the link @param on 1 to keep, 0 to forget */
void tpp_link_trace_keep(tpp_link *l, uint32_t on);

/** Remembers the size and the control byte of the unit that is being received, for the
 * PKT_DROP of a counter that counts its drop. */
#define TPP_LINK_TR_UNIT(l, unit, len)              \
    ((void)((l)->kept.trace_unit = (uint16_t)(len), \
            (l)->kept.trace_ctl = (uint8_t)((len) > 0u ? (unit)[0] & 0x3Fu : 0u)))

/** One site: the event code with the fields named in the rest of the arguments (at least
 * one). */
#define TPP_LINK_TR(l, code, ...) \
    tpp_link_trace_emit((l), (code), &(const tpp_link_tr_args){__VA_ARGS__})
/** The nonces of the session are kept (on 1) or let go (on 0) around the completions of a
 * loss. */
#define TPP_LINK_TR_KEEP(l, on) tpp_link_trace_keep((l), (on))
#else
/** Off: not code. */
#define TPP_LINK_TR_UNIT(l, unit, len) ((void)0)
/** Off: the site is not code. Its arguments are not evaluated and not compiled. */
#define TPP_LINK_TR(l, code, ...) ((void)0)
/** Off: not code. */
#define TPP_LINK_TR_KEEP(l, on) ((void)0)
#endif

#ifdef __cplusplus
}
#endif
#endif /* TPP_LINK_CORE_TRACE_H_ */
