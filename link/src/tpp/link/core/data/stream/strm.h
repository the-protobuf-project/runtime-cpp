// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/src/tpp/link/core/data/stream/strm.h
 * Streaming calls (spec.md section 7.7), internal to the core: what the call tables, the channel sender, the receive path and the public
 * functions of streaming share. With TPP_LINK_STREAMING 0 every function here is an inline stand-in that does nothing, so the callers need no
 * #if and no code or byte of streaming is built. Implemented in strm_tab.c (the entries and their credit), strm_send.c (the sends and
 * consume), strm_rx.c (admission and delivery), strm_done.c (the end of a stream message, cancel, deadline, REPLY) and strm_flush.c (the messages
 * built from a call entry). The window of this side is kept.stream_window, the peer's is in session.peer_capabilities bits 7-4.
 * @ingroup link_stream */
#ifndef TPP_LINK_CORE_STRM_H_
#define TPP_LINK_CORE_STRM_H_

#include <stdint.h>

#include "tpp/link.h"
#include "tpp/link/core/data/channel/chan_rx.h"
#include "tpp/link/core/data/channel/chan_tx.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The answer of the admission of a stream message that is OK now and delivers nothing (the call has ended: spec.md section 5.4 step 8); no final ACK status has this value. */
enum { TPP_LINK_AS_ENDED = 0x100 };

/** Bits of tpp_link_stream.flags. END: the caller accepted its END, the callee received it. END_WAIT: the caller's END waits for the channel. GRANT_WAIT: a grant is pending. */
enum { TPP_LINK_STF_END = 1, TPP_LINK_STF_END_WAIT = 2, TPP_LINK_STF_GRANT_WAIT = 4 };

/** True for the five kinds of streaming, ITEM to RGRANT; always 0 with streaming built out, where the kinds 4 to 8 are as unknown as those above them. */
static inline int tpp_link_strm_kind(uint32_t kind) {
    return TPP_LINK_STREAMING && kind >= (uint32_t)TPP_LINK_KIND_ITEM && kind <= (uint32_t)TPP_LINK_KIND_RGRANT;
}

#if TPP_LINK_STREAMING

/** True when this side streams: its stream_window is not 0. Otherwise the kinds 4 to 8 are as unknown as the kinds above them. */
int tpp_link_strm_on(const tpp_link *l);

/** Sets the counters of a new issued call (limit = the peer's window, granted = the own); the entry is already zeroed. */
void tpp_link_strm_o_init(tpp_link *l, tpp_link_call_out *e);

/** Sets the counters of a new served call (limit = the peer's window, granted = the own); the entry is already zeroed. */
void tpp_link_strm_i_init(tpp_link *l, tpp_link_call_in *e);

/** Step 8 of spec.md section 5.4 for the kinds 4 to 8: *status is a final ACK status, or TPP_LINK_AS_ENDED. Returns OK. */
int32_t tpp_link_strm_admit(tpp_link *l, const tpp_link_msg_head *h, uint32_t *status);

/** Completion of a message of the kinds 4 to 8 (spec.md section 7.3): the final ACK status is *status; returns OK. */
int32_t tpp_link_strm_deliver(tpp_link *l, const tpp_link_rx_msg *m, uint32_t *status);

/** The final ACK of an ITEM, END, RITEM, GRANT or RGRANT arrived (or its 9th BUSY): spec.md section 7.7, "failure of a stream message at its sender". */
int32_t tpp_link_strm_tx_done(tpp_link *l, const tpp_link_tx_done *d);

/** Gives the position of every channel that is free to the waiting grants, then the waiting ENDs (a CANCEL has been given its turn before). */
void tpp_link_strm_flush(tpp_link *l);

/**
 * The first packet of the END, GRANT or RGRANT that channel c has in flight is taken (also the first after a BUSY resend): keeps its call id in sent_end and
 * its limit in spare[1] (a grant is built now: granted becomes the current limit and the grant is no longer pending). 0 when the entry is gone.
 */
int tpp_link_strm_snapshot(tpp_link *l, tpp_link_channel *c);

/** True when an END or a grant of a call on channel waits for the channel's position: the application's acknowledged sends on it wait too (spec.md section 6.7). */
int tpp_link_strm_waiting(const tpp_link *l, uint32_t channel);

/** True when the stream message that channel c has in flight belongs to a call that is no longer open at this side: a BUSY for it is not answered by a resend. */
int tpp_link_strm_stale(const tpp_link *l, const tpp_link_channel *c);

/** The issued call index stops (cancel, deadline, REPLY): drops its waiting END and RGRANT and the ITEM or END or RGRANT that has no packet taken or waits for a BUSY resend; 1 when a message of it is still in flight. */
int tpp_link_strm_o_stop(tpp_link *l, uint32_t index);

/** The served call index stops (CANCEL, deadline): drops its RITEM and GRANT that have no packet taken or wait for a BUSY resend; 1 when the position of its channel became free. */
int tpp_link_strm_i_stop(tpp_link *l, uint32_t index);

/** The send calls of the application (spec.md sections 6.7 and 7.7): their local results are in the order of 6.7. */
int32_t tpp_link_strm_item(tpp_link *l, uint32_t call_id, const uint8_t *payload, uint32_t len);
/** An END of the request stream of an issued call. */
int32_t tpp_link_strm_end(tpp_link *l, uint32_t call_id);
/** An RITEM of the reply stream of a served call. */
int32_t tpp_link_strm_ritem(tpp_link *l, uint32_t call_id, const uint8_t *payload, uint32_t len);
/** consume(call, n) of the caller (side 0) or the callee (side 1): spec.md section 7.7, rule 2. */
int32_t tpp_link_strm_consume(tpp_link *l, uint32_t side, uint32_t call_id, uint32_t n);

#else

/** Streaming is built out: no link streams. */
static inline int tpp_link_strm_on(const tpp_link *l) { (void)l; return 0; }
/** Built out: nothing to start. */
static inline void tpp_link_strm_o_init(tpp_link *l, tpp_link_call_out *e) { (void)l; (void)e; }
/** Built out: nothing to start. */
static inline void tpp_link_strm_i_init(tpp_link *l, tpp_link_call_in *e) { (void)l; (void)e; }
/** Built out: a kind 4 to 8 is answered UNSUPPORTED. */
static inline int32_t tpp_link_strm_admit(tpp_link *l, const tpp_link_msg_head *h, uint32_t *status) {
    (void)l; (void)h; *status = (uint32_t)TPP_LINK_AS_UNSUPPORTED; return TPP_LINK_OK;
}
/** Built out: a kind 4 to 8 is answered UNSUPPORTED. */
static inline int32_t tpp_link_strm_deliver(tpp_link *l, const tpp_link_rx_msg *m, uint32_t *status) {
    (void)l; (void)m; *status = (uint32_t)TPP_LINK_AS_UNSUPPORTED; return TPP_LINK_OK;
}
/** Built out: no stream message is ever sent. */
static inline int32_t tpp_link_strm_tx_done(tpp_link *l, const tpp_link_tx_done *d) { (void)l; (void)d; return TPP_LINK_E_INVALID_ARGUMENT; }
/** Built out: nothing waits. */
static inline void tpp_link_strm_flush(tpp_link *l) { (void)l; }
/** Built out: no entry-built stream message. */
static inline int tpp_link_strm_snapshot(tpp_link *l, tpp_link_channel *c) { (void)l; (void)c; return 0; }
/** Built out: nothing waits. */
static inline int tpp_link_strm_waiting(const tpp_link *l, uint32_t channel) { (void)l; (void)channel; return 0; }
/** Built out: no stream message. */
static inline int tpp_link_strm_stale(const tpp_link *l, const tpp_link_channel *c) { (void)l; (void)c; return 0; }
/** Built out: nothing to drop. */
static inline int tpp_link_strm_o_stop(tpp_link *l, uint32_t index) { (void)l; (void)index; return 0; }
/** Built out: nothing to drop. */
static inline int tpp_link_strm_i_stop(tpp_link *l, uint32_t index) { (void)l; (void)index; return 0; }
/** Built out: UNSUPPORTED. */
static inline int32_t tpp_link_strm_item(tpp_link *l, uint32_t call_id, const uint8_t *payload, uint32_t len) {
    (void)l; (void)call_id; (void)payload; (void)len; return TPP_LINK_E_UNSUPPORTED;
}
/** Built out: UNSUPPORTED. */
static inline int32_t tpp_link_strm_end(tpp_link *l, uint32_t call_id) { (void)l; (void)call_id; return TPP_LINK_E_UNSUPPORTED; }
/** Built out: UNSUPPORTED. */
static inline int32_t tpp_link_strm_ritem(tpp_link *l, uint32_t call_id, const uint8_t *payload, uint32_t len) {
    (void)l; (void)call_id; (void)payload; (void)len; return TPP_LINK_E_UNSUPPORTED;
}
/** Built out: UNSUPPORTED. */
static inline int32_t tpp_link_strm_consume(tpp_link *l, uint32_t side, uint32_t call_id, uint32_t n) {
    (void)l; (void)side; (void)call_id; (void)n; return TPP_LINK_E_UNSUPPORTED;
}

#endif

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_CORE_STRM_H_ */
