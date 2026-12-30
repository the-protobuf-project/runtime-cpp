// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/include/tpp/link/trace.h
 * Call tracing (docs/tracing.md, tracing-events.md, tracing-hooks.md): the event that the core gives to config.on_trace, its codes and the groups of the mask. Nothing in an
 * event is a pointer to data of the core, a payload byte or a key. The numbers are those of the Kotlin and Go runtimes (TraceCode, trace.Code) and never change.
 * The core calls the hook only when it was built with TPP_LINK_TRACE 1 (--//link:trace=true, -DTPP_LINK_TRACE=ON); otherwise the fields of the config are ignored.
 * Included by tpp/link/types.h.
 * @ingroup link_abi */
#ifndef TPP_LINK_LINK_TRACE_H_
#define TPP_LINK_LINK_TRACE_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** The version of the list of events (tracing-events.md): a consumer ignores a code or a field it does not know. */
#define TPP_LINK_TRACE_VERSION 1u

/** The codes of tpp_link_trace.code (tracing-events.md section 2). */
enum {
    TPP_LINK_TR_SESSION_OPEN = 1, /**< the state became OPEN; aux: agreed ids */
    TPP_LINK_TR_SESSION_LOST = 2, /**< after the completions of everything in flight; aux: the cause (spec 8.7); not for a local close */
    TPP_LINK_TR_START = 3,        /**< a call, a publish or a stream message was accepted; size: payload; aux: deadline_ms of a REQUEST */
    /// the first packet of the message was taken; seq is known; size: bytes of the body of that packet (the message head and payload in a first fragment)
    TPP_LINK_TR_FIRST_OUT = 4,
    /// a packet of the message was taken again; aux: the number of the retry; size: bytes of the body of the packet, as FIRST_OUT
    TPP_LINK_TR_RETX = 5,
    TPP_LINK_TR_ACKED = 6,         /**< the final ACK of an own message arrived; status: the ACK status */
    TPP_LINK_TR_IN = 7,            /**< a whole message arrived and was admitted, before it is delivered; size: payload; status: of a REPLY, its call status */
    TPP_LINK_TR_HANDLER_BEGIN = 8, /**< the handler of a REQUEST, PUBLISH or item starts */
    TPP_LINK_TR_HANDLER_END = 9,   /**< it returns; status: its result as an ACK status */
    TPP_LINK_TR_REPLY_QUEUED = 10, /**< the reply() of the callee was accepted; status: the call status; size: response bytes */
    TPP_LINK_TR_DONE = 11,         /**< the call or message is finished at this end; status: the Link status (spec 7.5); aux: retransmissions of the message */
    TPP_LINK_TR_PKT_OUT = 12,      /**< a unit was handed to the transport; size: unit bytes */
    TPP_LINK_TR_PKT_IN = 13,       /**< a unit was received and parsed; size: unit bytes */
    TPP_LINK_TR_PKT_DROP = 14      /**< a received unit was dropped; size: unit bytes; aux: the drop reason (the order of the drop counters) */
};

/** The groups of tpp_link_config.trace_mask: a bit for each. A mask of 0 gives no event. */
enum {
    TPP_LINK_TRACE_SESSION = 1, /**< SESSION_OPEN and SESSION_LOST */
    TPP_LINK_TRACE_CALLS = 2,   /**< the events of the kinds PUBLISH, REQUEST, REPLY and CANCEL */
    TPP_LINK_TRACE_ITEMS = 4,   /**< the events of the kinds ITEM, END, RITEM, GRANT and RGRANT */
    TPP_LINK_TRACE_PACKETS = 8, /**< PKT_OUT, PKT_IN and PKT_DROP */
    TPP_LINK_TRACE_DEFAULT = 3, /**< session and calls */
    TPP_LINK_TRACE_ALL = 15     /**< every group */
};

/** The link a trace event belongs to (declared in types.h). */
struct tpp_link;

/**
 * One trace event (tracing-events.md section 1). Valid only during the call of the hook; a field that does not apply to the code is 0. The hook runs inside the entry point that caused
 * the event, in the in-callback state: a call into the link from it answers BAD_STATE. It must not block.
 */
typedef struct tpp_link_trace {
    /** @{ */ uint32_t struct_size, abi_version; /**< the library's sizeof and TPP_LINK_ABI_VERSION */ /** @} */
    struct tpp_link *link;                                                                             /**< the link it belongs to */
    uint64_t now_ms; /**< the time given to the entry point; the hook reads a finer clock itself */
    /** @{ */ uint32_t n, code; /**< the number of the event on this link (from 1, +1 for each event that passed the mask), and TPP_LINK_TR_* */ /** @} */
    /** @{ */ uint32_t my_nonce, peer_nonce; /**< the session key; peer_nonce is 0 before it is known */                                         /** @} */
    uint32_t side; /**< 0: this end issued the call or message, 1: the peer did */
    /** @{ */ uint32_t channel, kind, id;
    /**< the channel; the kind nibble (spec 7.1: 0 PUBLISH, 1 REQUEST, 2 REPLY, 3 CANCEL, 4 ITEM .. 8 RGRANT); the method or topic id */ /** @} */
    /** @{ */ uint32_t call_id, seq, ackreq;
    /**< 0 for a publish; the sequence number once the first packet is taken; 1 in the acknowledged sequence space */ /** @} */
    /** @{ */ uint32_t status, size, aux; /**< by code, see TPP_LINK_TR_* */                                          /** @} */
    /** @{ */ uint32_t ptype, pflags;
    /**< packet events: the packet type (0 HELLO, 1 DATA, 2 ACK, 3 SEALED) and the flag nibble of the control byte */ /** @} */
} tpp_link_trace;

#ifdef __cplusplus
}
#endif
#endif /* TPP_LINK_LINK_TRACE_H_ */
