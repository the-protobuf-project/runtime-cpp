/**
 * @file functions.h
 * Link public functions (api.md section 2). All times are uint64_t milliseconds from a monotonic caller clock.
 * No function allocates, blocks, or calls the operating system. Included by tpp/link.h.
 */
#ifndef TPP_LINK_LINK_FUNCTIONS_H_
#define TPP_LINK_LINK_FUNCTIONS_H_

#include <stdint.h>

#include "tpp/link/codes.h"
#include "tpp/link/types.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The library's ABI number, encoded as TPP_LINK_ABI_VERSION. */
uint32_t tpp_link_abi_version(void);

/** Bytes tpp_link_init needs (state and all slots); 0 if cfg is invalid. */
uint32_t tpp_link_state_size(const tpp_link_config *cfg);

/**
 * Bytes the poll_send buffer must have (framing included) for cfg.mtu; 0 if cfg is invalid. On a datagram binding it is
 * the mtu; on a stream binding it is 1 + Fmax + 1 (spec.md section 4.4; Fmax = n + ceil(n/254), n = mtu, plus 4 with CRC).
 */
uint32_t tpp_link_wire_unit_size(const tpp_link_config *cfg);

/** Take the memory (aligned to TPP_LINK_ALIGN, at least tpp_link_state_size bytes); check size, alignment and ABI. On failure the memory stays the caller's. */
int32_t tpp_link_init(void *memory, uint32_t memory_len, const tpp_link_config *cfg, tpp_link **out);

/** Give the memory back. Runs no callback; open calls are dropped. BAD_STATE inside a callback. */
int32_t tpp_link_deinit(tpp_link *l);

/** Start the handshake from CLOSED (else ignored, returns OK). nonce is not 0 and differs from the previous attempt's. */
int32_t tpp_link_transport_up(tpp_link *l, uint32_t nonce, uint64_t now_ms);

/** Lose the session; every open call ends UNAVAILABLE; the state is CLOSED. May run callbacks. */
int32_t tpp_link_transport_down(tpp_link *l, uint64_t now_ms);

/**
 * Local close (spec.md section 8.5), reason 0..255 (above is INVALID_ARGUMENT). Every open call and acknowledged publish ends
 * UNAVAILABLE at once (no EV_LOST). From ESTABLISHED or OPEN the CLOSE is queued and the next poll_send hands it out; from
 * HELLO the state is CLOSED at once. BAD_STATE inside a callback.
 */
int32_t tpp_link_close(tpp_link *l, uint32_t reason, uint64_t now_ms);

/**
 * The transport reports a new unit size, >= 20 (>= 24 with the CRC trailer on a datagram binding; else INVALID_ARGUMENT); messages started later
 * use it. Like the other entry points it first runs the timers that are due. A size below the packet size kept for a message in flight loses the
 * session at once with TPP_LINK_LOST_MTU: the completions, then EV_LOST, run before it returns. May run callbacks. BAD_STATE inside a callback.
 */
int32_t tpp_link_set_mtu(tpp_link *l, uint32_t mtu, uint64_t now_ms);

/** Bytes arrived: one unit (boundaries) or any chunk of a stream. Never keeps data. May run callbacks. BAD_STATE inside a callback. */
int32_t tpp_link_receive(tpp_link *l, const uint8_t *data, uint32_t len, uint64_t now_ms);

/** Time is now: run due timers. May run callbacks. BAD_STATE inside a callback. */
int32_t tpp_link_tick(tpp_link *l, uint64_t now_ms);

/** When tick must run next (milliseconds, the caller's clock), or TPP_LINK_NO_DEADLINE. */
uint64_t tpp_link_next_deadline(const tpp_link *l);

/**
 * Write the next unit to send into out, or set *out_len = 0. Call until 0 after every other call. cap must be at least
 * tpp_link_wire_unit_size (else BUFFER_TOO_SMALL). A unit returned here is taken: the core never offers it again.
 */
int32_t tpp_link_poll_send(tpp_link *l, uint8_t *out, uint32_t cap, uint32_t *out_len, uint64_t now_ms);

/** Queue a publish (best effort, or acknowledged with TPP_LINK_PUB_ACK). The payload is copied. */
int32_t tpp_link_publish(tpp_link *l, const tpp_link_publish_args *a, uint64_t now_ms);

/** Start a call; *call_id receives its id. For every accepted call on_result runs exactly once: with the reply's status, DEADLINE_EXCEEDED, UNAVAILABLE, or CANCELLED (inside tpp_link_cancel). May run callbacks. */
int32_t tpp_link_call(tpp_link *l, const tpp_link_call_args *a, uint32_t *call_id, uint64_t now_ms);

/**
 * Complete the call at once: on_result runs inside tpp_link_cancel with status CANCELLED (spec.md section 7.4). OK also for a
 * call already being cancelled (its deadline passed after the REQUEST was acknowledged), with no further effect. NOT_FOUND: the
 * call never existed, was completed by a reply (a REPLY already received included), or was freed.
 */
int32_t tpp_link_cancel(tpp_link *l, uint32_t call_id, uint64_t now_ms);

/** Answer a served call; status 0..16 (else INVALID_ARGUMENT); payload is the response when 0, else optional detail. NOT_FOUND: no such call. */
int32_t tpp_link_reply(tpp_link *l, uint32_t call_id, int32_t status, const uint8_t *payload, uint32_t len, uint64_t now_ms);

/** PING on channel 0, empty payload, allowed in ESTABLISHED and OPEN; on_result (may be NULL) runs once with call_id 0. */
int32_t tpp_link_ping(tpp_link *l, void *user, void (*on_result)(void *user, const tpp_link_result *r), uint64_t now_ms);

/** The session state: TPP_LINK_STATE_*. A NULL link reads as CLOSED. */
uint32_t tpp_link_get_state(const tpp_link *l);

/** Fill out (the caller sets struct_size) with the agreed session facts; only the fields inside struct_size are written. */
int32_t tpp_link_get_peer_info(const tpp_link *l, tpp_link_peer_info *out);

/** Fill out (the caller sets struct_size) with the counters; UNSUPPORTED with zeros when built with TPP_LINK_COUNTERS=0. */
int32_t tpp_link_get_counters(const tpp_link *l, tpp_link_counters *out);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_LINK_FUNCTIONS_H_ */
