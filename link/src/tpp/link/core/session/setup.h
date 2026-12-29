// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/src/tpp/link/core/session/setup.h
 * The session layer, part two (spec.md sections 8.5, 8.6 and 9): channel 0 control opcodes (SETUP, PING, CLOSE), the SETUP TLVs, the
 * agreement on names, schemas and codecs, and the step to OPEN. Calls the data modules (to queue SETUP and PING) and events.
 * @ingroup link_session */
#ifndef TPP_LINK_CORE_SETUP_H_
#define TPP_LINK_CORE_SETUP_H_

#include <stdint.h>

#include "tpp/link.h"
#include "tpp/link/core/state.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Builds my SETUP payload (spec.md section 8.5): NAMES (k = min(own n, peer n) with its digest), SCHEMA, CODECS, at most 64 bytes. */
int32_t tpp_link_setup_build(tpp_link *l, uint8_t *out, uint32_t cap, uint32_t *len);

/** Queues my SETUP on channel 0 (on entering ESTABLISHED). WOULD_BLOCK is not possible: channel 0 has its own slot. */
int32_t tpp_link_setup_queue(tpp_link *l);

/**
 * Processes the peer's SETUP (spec.md section 8.5): scans the TLVs left to right (first failure decides), computes the agreement of
 * section 9 and raises NAMES_DIFFER, SCHEMAS_DIFFER, NO_CODEC and OPEN in that order. *status is the final ACK status (OK, MALFORMED,
 * UNSUPPORTED, or UNSUPPORTED for a second SETUP).
 */
int32_t tpp_link_setup_receive(tpp_link *l, const uint8_t *payload, uint32_t len, uint32_t *status);

/** My SETUP got its final status (OK sets setup_acked; MALFORMED, UNSUPPORTED or TOO_LARGE refuse it and raise EV_NOT_OPEN). Then checks for OPEN. */
int32_t tpp_link_setup_acked(tpp_link *l, uint32_t status);

/** Delivers a channel 0 opcode (SETUP, PING, CLOSE, others UNSUPPORTED) at completion; PING above 8 bytes is MALFORMED; CLOSE asks for a session loss. */
int32_t tpp_link_ctl_deliver(tpp_link *l, uint32_t opcode, const uint8_t *payload, uint32_t len, uint32_t *status);

/** Queues a PING on channel 0 for tpp_link_ping, keeping user and on_result until it ends. NOT_OPEN before ESTABLISHED, WOULD_BLOCK if channel 0 is busy. */
int32_t tpp_link_ctl_ping(tpp_link *l, void *user, tpp_link_result_fn on_result);

/** The PING (if any) got its final status or the session was lost: runs on_result with the mapped status (UNAVAILABLE on loss). */
int32_t tpp_link_ctl_ping_done(tpp_link *l, uint32_t ack_status, int32_t lost);

/** Checks an id against the agreed names (32..31+agreed count); UNKNOWN_ID otherwise. Used for sending and for admission. */
int32_t tpp_link_names_check(const tpp_link *l, uint32_t id);

/** The digest of the first k entries of my table: names_prefix_digests[k], or names_digest for k = names_count without the array; NOT_FOUND if none. */
int32_t tpp_link_names_digest(const tpp_link *l, uint32_t k, uint32_t *digest);

/** A SETUP of the session was refused with status (MALFORMED, UNSUPPORTED or TOO_LARGE): the refusal stops setup_timeout and raises ESTABLISHED_NOT_OPEN with the status (spec.md section 8.6). A refusal after the peer's SETUP was processed OK is not one. */
int32_t tpp_link_setup_refused(tpp_link *l, uint32_t status);

/** True when the peer's SETUP of this session was processed OK or refused (spec.md section 8.5): another SETUP is answered UNSUPPORTED and not processed. */
int tpp_link_setup_seen(const tpp_link *l);

/** Picks the codec of each direction (spec.md section 9.2) from the peer's CODECS list; -1 for none. Raises nothing. OK when the directions have a codec, NO_CODEC when they have none. */
int32_t tpp_link_codec_pick(tpp_link *l, const uint8_t *peer, uint32_t peer_len);

/** NO_CODEC when the codec of the sending direction is none and payload_len is above 0 (spec.md section 9.2); OK otherwise. */
int32_t tpp_link_codec_check(const tpp_link *l, uint32_t payload_len);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_CORE_SETUP_H_ */
