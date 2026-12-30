// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/include/tpp/link/core/options.h
 * The build options of the core (0 or 1, set by the build description: Bazel flags, CMake
 * options, Kconfig) and the build constants: TPP_LINK_COUNTERS, TPP_LINK_CALLS,
 * TPP_LINK_STREAM, TPP_LINK_STREAMING, TPP_LINK_SECURITY, TPP_LINK_TRACE and
 * TPP_LINK_STREAM_WINDOW_MAX. state.h includes it.
 * @ingroup link_abi */
#ifndef TPP_LINK_CORE_OPTIONS_H_
#define TPP_LINK_CORE_OPTIONS_H_

#ifndef TPP_LINK_COUNTERS
/** Build option: 1 (the default) keeps the 35 counters of spec.md section 13 in the
 * state, 0 leaves them out. */
#define TPP_LINK_COUNTERS 1
#endif

#ifndef TPP_LINK_CALLS
/**
 * Build option: 1 (the default) keeps calls (REQUEST, REPLY and CANCEL), 0 leaves their
 * code out (calls_off.c stands in). The public functions stay: tpp_link_call,
 * tpp_link_cancel and tpp_link_reply return TPP_LINK_E_UNSUPPORTED; a REQUEST that
 * arrives is answered UNSUPPORTED, the rule of spec.md section 5.4 step 4 for a kind the
 * receiver does not implement (not specified for this case; a measurement, not a
 * decision). A REPLY and a CANCEL find no call, which the table of kinds in section 7.1
 * already answers OK (a REPLY that matches no open call is dropped). The state block
 * keeps the call tables, so its size does not change.
 */
#define TPP_LINK_CALLS 1
#endif

#ifndef TPP_LINK_STREAM
/**
 * Build option: 1 (the default) keeps the stream binding (COBS frame, frame splitter, the
 * extra 00), 0 leaves its code out. The public functions stay: a configuration without
 * TPP_LINK_T_BOUNDARIES is then refused by tpp_link_init with TPP_LINK_E_UNSUPPORTED
 * (tpp_link_state_size and tpp_link_wire_unit_size return 0), the nearest rules being the
 * UNSUPPORTED status of spec.md section 3.3 ("a feature of a later version") and the
 * UNSUPPORTED of tpp_link_get_counters when the counters are built out (not specified for
 * this case; a measurement, not a decision). A link that exists is a datagram link, so no
 * stream byte is ever read or written.
 */
#define TPP_LINK_STREAM 1
#endif

#ifndef TPP_LINK_STREAMING
/**
 * Build option: 1 (the default) keeps streaming calls (the kinds ITEM, END, RITEM, GRANT
 * and RGRANT, spec.md section 7.7), 0 leaves their code out and adds no byte to a call
 * entry: the kinds 4 to 8 are then answered UNSUPPORTED as the kinds above them, HELLO
 * sends stream_window 0 and the public functions of streaming (tpp_link_send_item and the
 * others) return TPP_LINK_E_UNSUPPORTED. Streaming needs calls: with TPP_LINK_CALLS 0 it
 * is 0 whatever is asked. Whether a link streams is its configuration, stream_window
 * (tpp_link_config), 0 by default.
 */
#define TPP_LINK_STREAMING 1
#endif
#if TPP_LINK_STREAMING && !TPP_LINK_CALLS
#undef TPP_LINK_STREAMING
/** Streaming is 0 whenever calls are built out. */
#define TPP_LINK_STREAMING 0
#endif

#ifndef TPP_LINK_SECURITY
/**
 * Build option: 0 (the default) leaves Link's own protection (spec.md sections 3.7 and
 * 10) out and the core is what it was before the option existed; 1 adds the Noise
 * handshake, the SEALED packet and the replay window, which call the crypto interface of
 * tpp/link/security.h. The option only adds: a link of such a build is still an off side
 * until tpp_link_security_enable makes it required. Needs no other option. WARNING: the
 * design needs an independent review before a product relies on it.
 */
#define TPP_LINK_SECURITY 0
#endif

#ifndef TPP_LINK_TRACE
/**
 * Build option: 0 (the default) compiles no emission site of call tracing and leaves the
 * three trace fields of tpp_link_config unused (they are not copied into the link: the
 * state and the object code of every core file are what they were before the option
 * existed, tools/check_trace_off.sh); 1 calls config.on_trace with one event
 * (tpp/link/trace.h) at each moment of tracing-events.md that the core has. The event is
 * a value on the stack: no allocation, no payload byte, no key.
 */
#define TPP_LINK_TRACE 0
#endif
#if TPP_LINK_TRACE
/**
 * The members that call tracing adds to tpp_link_kept (state.h): the hook and its
 * context, the number of the last event, the nonces of a session that is being lost
 * (session_lose renews them before the completions run, and the events of those
 * completions carry the old key), the size of the unit being received (for PKT_DROP), the
 * mask, the flags (bit 0: the nonces are held) and the control byte of that unit. 28
 * bytes on 32 bits; nothing off.
 */
// clang-format off
#define TPP_LINK_KEPT_TRACE void (*on_trace)(void *user, const tpp_link_trace *e); void *trace_user; uint32_t trace_n, trace_my, trace_peer; uint16_t trace_unit; uint8_t trace_mask, trace_flags, trace_ctl;
// clang-format on
#else
/** Call tracing is off: no member. */
#define TPP_LINK_KEPT_TRACE
#endif

#ifndef TPP_LINK_STREAM_WINDOW_MAX
/** Build constant: the largest stream_window a configuration may ask for, 0..15 (spec.md
 * sections 3.4 and 13); a build without streaming allows only 0. */
#define TPP_LINK_STREAM_WINDOW_MAX 15
#endif
#if TPP_LINK_STREAM_WINDOW_MAX < 0 || TPP_LINK_STREAM_WINDOW_MAX > 15
#error "TPP_LINK_STREAM_WINDOW_MAX is 0..15: the window is 4 bits of HELLO"
#endif
#if !TPP_LINK_STREAMING
#undef TPP_LINK_STREAM_WINDOW_MAX
/** Without streaming the largest stream_window is 0. */
#define TPP_LINK_STREAM_WINDOW_MAX 0
#endif

#endif /* TPP_LINK_CORE_OPTIONS_H_ */
