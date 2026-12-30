// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/include/tpp/link/functions.h
 * Link public functions (api.md section 2). All times are uint64_t milliseconds from a
 * monotonic caller clock. No function allocates, blocks, or calls the operating system.
 * Included by tpp/link.h.
 * @ingroup link_abi */
#ifndef TPP_LINK_LINK_FUNCTIONS_H_
#define TPP_LINK_LINK_FUNCTIONS_H_

#include <stdint.h>

#include "tpp/link/codes.h"
#include "tpp/link/types.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The library's ABI number, encoded as TPP_LINK_ABI_VERSION. @return
 * TPP_LINK_ABI_VERSION of the library */
uint32_t tpp_link_abi_version(void);

/** Bytes tpp_link_init needs (state and all slots); 0 if cfg is invalid. @param cfg the
 * configuration @return the bytes, or 0 when cfg is invalid */
uint32_t tpp_link_state_size(const tpp_link_config *cfg);

/**
 * Bytes the poll_send buffer must have (framing included) for cfg.mtu; 0 if cfg is
 invalid. On a datagram binding it is
 * the mtu; on a stream binding it is 1 + Fmax + 1 (spec.md section 4.4; Fmax = n +
 ceil(n/254), n = mtu, plus 4 with CRC).
 @param cfg the configuration @return the bytes, or 0 when cfg is invalid */
uint32_t tpp_link_wire_unit_size(const tpp_link_config *cfg);

/** Take the memory (aligned to TPP_LINK_ALIGN, at least tpp_link_state_size bytes); check
 * size, alignment and ABI. On failure the memory stays the caller's. @param memory the
 * caller memory, aligned to TPP_LINK_ALIGN @param memory_len its bytes, at least
 * tpp_link_state_size @param cfg the configuration @param out receives the link @return
 * TPP_LINK_OK, or an error code as above */
int32_t tpp_link_init(void *memory, uint32_t memory_len, const tpp_link_config *cfg,
                      tpp_link **out);

/** Give the memory back. Runs no callback; open calls are dropped. BAD_STATE inside a
 * callback. @param l the link @return TPP_LINK_OK, or an error code as above */
int32_t tpp_link_deinit(tpp_link *l);

/** Start the handshake from CLOSED (else ignored, returns OK). nonce is not 0 and differs
 * from the previous attempt's. @param l the link @param nonce the nonce of this attempt:
 * not 0, and not the previous one @param now_ms the time now, in ms @return TPP_LINK_OK,
 * or an error code as above */
int32_t tpp_link_transport_up(tpp_link *l, uint32_t nonce, uint64_t now_ms);

/** Lose the session; every open call ends UNAVAILABLE; the state is CLOSED. May run
 * callbacks. @param l the link @param now_ms the time now, in ms @return TPP_LINK_OK, or
 * an error code as above */
int32_t tpp_link_transport_down(tpp_link *l, uint64_t now_ms);

/**
 * Local close (spec.md section 8.5), reason 0..255 (above is INVALID_ARGUMENT). Every
 open call and acknowledged publish ends
 * UNAVAILABLE at once (no EV_LOST). From ESTABLISHED or OPEN the CLOSE is queued and the
 next poll_send hands it out; from
 * HELLO the state is CLOSED at once. BAD_STATE inside a callback.
 @param l the link @param reason the reason, 0 to 255 @param now_ms the time now, in ms
 @return TPP_LINK_OK, or an error code as above */
int32_t tpp_link_close(tpp_link *l, uint32_t reason, uint64_t now_ms);

/**
 * The transport reports a new unit size, >= 20 (>= 24 with the CRC trailer on a datagram
 binding; else INVALID_ARGUMENT); messages started later
 * use it. Like the other entry points it first runs the timers that are due. A size below
 the packet size kept for a message in flight loses the
 * session at once with TPP_LINK_LOST_MTU: the completions, then EV_LOST, run before it
 returns. May run callbacks. BAD_STATE inside a callback.
 @param l the link @param mtu the new unit size @param now_ms the time now, in ms @return
 the transport reports a new unit size, >= 20 */
int32_t tpp_link_set_mtu(tpp_link *l, uint32_t mtu, uint64_t now_ms);

/** Bytes arrived: one unit (boundaries) or any chunk of a stream. Never keeps data. May
 * run callbacks. BAD_STATE inside a callback. @param l the link @param data the bytes
 * that arrived @param len their count @param now_ms the time now, in ms @return bytes
 * arrived */
int32_t tpp_link_receive(tpp_link *l, const uint8_t *data, uint32_t len, uint64_t now_ms);

/** Time is now: run due timers. May run callbacks. BAD_STATE inside a callback. @param l
 * the link @param now_ms the time now, in ms @return TPP_LINK_OK, or an error code as
 * above */
int32_t tpp_link_tick(tpp_link *l, uint64_t now_ms);

/** When tick must run next (milliseconds, the caller's clock), or TPP_LINK_NO_DEADLINE.
 * @param l the link @return when tick must run next, in the caller's ms, or
 * TPP_LINK_NO_DEADLINE */
uint64_t tpp_link_next_deadline(const tpp_link *l);

/**
 * Write the next unit to send into out, or set *out_len = 0. Call until 0 after every
 other call. cap must be at least
 * tpp_link_wire_unit_size (else BUFFER_TOO_SMALL). A unit returned here is taken: the
 core never offers it again.
 @param l the link @param out receives the unit @param cap the size of out, at least
 tpp_link_wire_unit_size @param out_len receives its length, 0 when there is none
 @param now_ms the time now, in ms @return TPP_LINK_OK, or an error code as above */
int32_t tpp_link_poll_send(tpp_link *l, uint8_t *out, uint32_t cap, uint32_t *out_len,
                           uint64_t now_ms);

/** Queue a publish (best effort, or acknowledged with TPP_LINK_PUB_ACK). The payload is
 * copied. @param l the link @param a what to publish @param now_ms the time now, in ms
 * @return TPP_LINK_OK, or an error code as above */
int32_t tpp_link_publish(tpp_link *l, const tpp_link_publish_args *a, uint64_t now_ms);

/** Start a call; *call_id receives its id. For every accepted call on_result runs exactly
 * once: with the reply's status, DEADLINE_EXCEEDED, UNAVAILABLE, or CANCELLED (inside
 * tpp_link_cancel). May run callbacks. @param l the link @param a the call @param call_id
 * receives the id of the call @param now_ms the time now, in ms @return TPP_LINK_OK, or
 * an error code as above */
int32_t tpp_link_call(tpp_link *l, const tpp_link_call_args *a, uint32_t *call_id,
                      uint64_t now_ms);

/**
 * Complete the call at once: on_result runs inside tpp_link_cancel with status CANCELLED
 (spec.md section 7.4). OK also for a
 * call already being cancelled (its deadline passed after the REQUEST was acknowledged),
 with no further effect. NOT_FOUND: the
 * call never existed, was completed by a reply (a REPLY already received included), or
 was freed.
 @param l the link @param call_id the call to end @param now_ms the time now, in ms
 @return TPP_LINK_OK, or an error code as above */
int32_t tpp_link_cancel(tpp_link *l, uint32_t call_id, uint64_t now_ms);

/** Answer a served call; status 0..16 (else INVALID_ARGUMENT); payload is the response
 * when 0, else optional detail. NOT_FOUND: no such call. @param l the link @param call_id
 * the served call @param status 0 for OK, else the status, up to 16 @param payload the
 * response, or the error detail @param len the bytes at payload @param now_ms the time
 * now, in ms @return TPP_LINK_OK, or an error code as above */
int32_t tpp_link_reply(tpp_link *l, uint32_t call_id, int32_t status,
                       const uint8_t *payload, uint32_t len, uint64_t now_ms);

/** The two ends of a call, for the side argument of tpp_link_consume: the caller (the
 * table of issued calls) and the callee (the table of served calls). */
#define TPP_LINK_SIDE_CALLER 0u
/** The callee end of a call: see TPP_LINK_SIDE_CALLER. */
#define TPP_LINK_SIDE_CALLEE 1u

/**
 * Send an ITEM of the request stream of an issued call (ABI 1.1, spec.md section 7.7);
 the payload is copied. Local results, in this order: INVALID_ARGUMENT (a
 * payload that is NULL with a length, or an item after the END of the call), NOT_FOUND
 (the call is not open at this side), NOT_OPEN, UNSUPPORTED (the
 * stream_window of either side is 0), TOO_LARGE, NO_CODEC, WOULD_BLOCK (no credit, the
 channel's position is held, or no slot; CAN_SEND follows).
 * WOULD_BLOCK goes away only by what the PEER answers (its ACK of the item in flight, its
 grant, after a cancel its ACK of the CANCEL, spec.md section 7.4): between
 * the WOULD_BLOCK and the next try, run tpp_link_poll_send and tpp_link_receive for this
 link and have the peer run its own; a loop that never lets the peer answer waits for
 ever.
 @param l the link @param call_id the issued call @param payload the item @param len the
 bytes at payload @param now_ms the time now, in ms @return TPP_LINK_OK, or an error code
 as above */
int32_t tpp_link_send_item(tpp_link *l, uint32_t call_id, const uint8_t *payload,
                           uint32_t len, uint64_t now_ms);

/** Close the request stream of an issued call with an END (ABI 1.1); OK means accepted:
 * it goes behind the last item. A second END is INVALID_ARGUMENT; the other results are
 * those of tpp_link_send_item. @param l the link @param call_id the issued call
 * @param now_ms the time now, in ms @return TPP_LINK_OK, or an error code as above */
int32_t tpp_link_end(tpp_link *l, uint32_t call_id, uint64_t now_ms);

/** Send an RITEM of the reply stream of a served call (ABI 1.1); the payload is copied.
 * The results are those of tpp_link_send_item, NOT_FOUND for a call that is not being
 * handled (a call that is open only as an issued call included). @param l the link
 * @param call_id the served call @param payload the item @param len the bytes at payload
 * @param now_ms the time now, in ms @return TPP_LINK_OK, or an error code as above */
int32_t tpp_link_send_ritem(tpp_link *l, uint32_t call_id, const uint8_t *payload,
                            uint32_t len, uint64_t now_ms);

/**
 * The application takes n items of the incoming stream of a call (ABI 1.1): the RITEMs at
 the caller (side TPP_LINK_SIDE_CALLER), the ITEMs at the callee. Delivery
 * never consumes. INVALID_ARGUMENT for n 0, NOT_FOUND when the call is not open at that
 side, INVALID_ARGUMENT when n is more than the items delivered and not
 * yet consumed; else OK, and a grant to the sender is built when enough credit is free. A
 call that was cancelled, expired, replied or lost is not open: its items that
 * the application kept are no longer owed, and a count that still includes them makes the
 consume of the next call INVALID_ARGUMENT, so no grant goes out.
 @param l the link @param side TPP_LINK_SIDE_CALLER or TPP_LINK_SIDE_CALLEE @param call_id
 the call @param n the items taken @param now_ms the time now, in ms @return the
 application takes n items of the incoming stream of a call (ABI 1.1) */
int32_t tpp_link_consume(tpp_link *l, uint32_t side, uint32_t call_id, uint32_t n,
                         uint64_t now_ms);

/** PING on channel 0, empty payload, allowed in ESTABLISHED and OPEN; on_result (may be
 * NULL) runs once with call_id 0. @param l the link @param user passed to on_result
 * @param on_result runs once with the result, or NULL @param now_ms the time now, in ms
 * @return TPP_LINK_OK, or an error code as above */
int32_t tpp_link_ping(tpp_link *l, void *user,
                      void (*on_result)(void *user, const tpp_link_result *r),
                      uint64_t now_ms);

/** The session state: TPP_LINK_STATE_*. A NULL link reads as CLOSED. @param l the link
 * @return the TPP_LINK_STATE_* of the session */
uint32_t tpp_link_get_state(const tpp_link *l);

/**
 * The now_ms of the entry point in progress, or of the last one when none is (ABI 1.2):
 the time that receive, tick, poll_send, publish, call, cancel, reply, send_item, end,
 * send_ritem, consume, ping, close, set_mtu and transport_up/down gave, and that the
 callback running inside them is called at. It never goes back: an entry point that
 * gave an earlier time than the one before reads as the one before (spec.md section 1). 0
 for a NULL link, for one that was never entered and for a link after tpp_link_deinit.
 * It reads one field: it may be called anywhere, a callback included, and it runs
 nothing.
 @param l the link @return the now_ms of the entry point in progress, or of the last one
 */
uint64_t tpp_link_now_ms(const tpp_link *l);

/** Fill out (the caller sets struct_size) with the agreed session facts, and since
 * ABI 1.1 the peer's stream_window; only the fields inside struct_size are written.
 * @param l the link @param out receives the facts @return TPP_LINK_OK, or an error code
 * as above */
int32_t tpp_link_get_peer_info(const tpp_link *l, tpp_link_peer_info *out);

/** Fill out (the caller sets struct_size) with the counters; UNSUPPORTED with zeros when
 * built with TPP_LINK_COUNTERS=0. @param l the link @param out receives the counters
 * @return TPP_LINK_OK, or an error code as above */
int32_t tpp_link_get_counters(const tpp_link *l, tpp_link_counters *out);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_LINK_FUNCTIONS_H_ */
