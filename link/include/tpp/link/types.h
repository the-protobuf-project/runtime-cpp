// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/include/tpp/link/types.h
 * Link public structs (api.md sections 2 and 3). Every struct starts with struct_size and abi_version,
 * has no implicit padding on 32-bit and 64-bit targets, and only ever grows by appended pairs of uint32_t.
 * Included by tpp/link.h.
 * @ingroup link_abi */
#ifndef TPP_LINK_LINK_TYPES_H_
#define TPP_LINK_LINK_TYPES_H_

#include <stdint.h>

#include "tpp/link/codes.h"
#include "tpp/link/trace.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The opaque link state; it lives in caller memory and only its address is meaningful. */
typedef struct tpp_link tpp_link;

/** A publish that arrived; passed to on_message. payload is valid until on_message returns. */
typedef struct tpp_link_message {
    /** @{ */ uint32_t struct_size, abi_version; /**< the library's sizeof and TPP_LINK_ABI_VERSION */ /** @} */
    tpp_link *link;                                                                                    /**< the link this arrived on */
    const uint8_t *payload;                                                                            /**< the payload bytes */
    /** @{ */ uint32_t channel, id, acknowledged, payload_len;
    /**< the channel, the message id, 1 when the sender asked for an acknowledgement, and the bytes at payload */ /** @} */
} tpp_link_message;

/** A call that arrived; passed to on_request. deadline_ms is what is left; payload is valid until on_request returns. */
typedef struct tpp_link_request {
    /** @{ */ uint32_t struct_size, abi_version; /**< the library's sizeof and TPP_LINK_ABI_VERSION */ /** @} */
    tpp_link *link;                                                                                    /**< the link this arrived on */
    const uint8_t *payload;                                                                            /**< the request bytes */
    /** @{ */ uint32_t channel, id, call_id, deadline_ms, payload_len, reserved;
    /**< the channel, the method id, the call id, the ms left of the deadline, the bytes at payload, and zero */ /** @} */
} tpp_link_request;

/**
 * An item of a streaming call that arrived (spec.md section 7.7); passed to on_item (an ITEM at the callee) or on_ritem (an RITEM at the caller).
 * payload is valid until the handler returns; the item counts as received only when the handler answers OK, and as consumed only by tpp_link_consume.
 */
typedef struct tpp_link_item {
    /** @{ */ uint32_t struct_size, abi_version; /**< the library's sizeof and TPP_LINK_ABI_VERSION */ /** @} */
    tpp_link *link;                                                                                    /**< the link this arrived on */
    const uint8_t *payload;                                                                            /**< the item bytes, in the codec of the call */
    /** @{ */ uint32_t channel, call_id, payload_len, reserved; /**< the channel, the call id, the bytes at payload, and zero */ /** @} */
} tpp_link_item;

/** The end of a call or acknowledged publish. payload is the response when status is 0, else the optional error detail of a REPLY (NULL when there is none); call_id is 0 for a publish. */
typedef struct tpp_link_result {
    /** @{ */ uint32_t struct_size, abi_version; /**< the library's sizeof and TPP_LINK_ABI_VERSION */ /** @} */
    tpp_link *link;                                                                                    /**< the link the call ran on */
    const uint8_t *payload;                                                                            /**< the response bytes, or NULL */
    /** @{ */ uint32_t call_id, status, payload_len, reserved;
    /**< the call id (0 for a publish), the status (0 = OK, else a TPP_LINK_E_* or the REPLY's status), the bytes at payload, and zero */ /** @} */
} tpp_link_result;

/** A session or flow event: TPP_LINK_EV_* with its argument. */
typedef struct tpp_link_event {
    /** @{ */ uint32_t struct_size, abi_version; /**< the library's sizeof and TPP_LINK_ABI_VERSION */ /** @} */
    tpp_link *link;                                                                                    /**< the link the event belongs to */
    uint32_t code;                                                                                     /**< TPP_LINK_EV_* */
    int32_t arg;                                                                                       /**< meaning depends on code */
    int32_t arg2;      /**< ABI 1.1: a second argument, 0 unless the code says (TPP_LINK_EV_STREAM_FAILED) */
    uint32_t reserved; /**< zero; keeps the count of uint32_t members even */
} tpp_link_event;

/** The configuration given to tpp_link_init. Zero means default for the fields that name a default. */
typedef struct tpp_link_config {
    /** @{ */ uint32_t struct_size, abi_version; /**< sizeof of this struct and TPP_LINK_ABI_VERSION, written by the caller */ /** @} */
    const uint32_t *names_prefix_digests;                         /**< NULL, or n+1 const entries d(0)..d(n); must outlive the link */
    const uint8_t *codecs;                                        /**< codec ids this side decodes and encodes, most preferred first; copied */
    void *user;                                                   /**< passed to every callback below */
    int32_t (*on_message)(void *user, const tpp_link_message *m); /**< a publish arrived; the result becomes the ACK status */
    int32_t (*on_request)(void *user, const tpp_link_request *r); /**< a call arrived; reply now or later with tpp_link_reply */
    void (*on_event)(void *user, const tpp_link_event *e);        /**< session and flow events (TPP_LINK_EV_*) */
    uint32_t (*nonce)(void *user);                                /**< NULL, or a fresh non-zero nonce for each restart of the handshake */
    uint32_t transport_flags;                                     /**< TPP_LINK_T_* facts of the transport binding */
    uint32_t max_packet;                                          /**< largest packet this side can receive, 20..65535; advertised in HELLO */
    uint32_t mtu;                                                 /**< transport unit at start (a stream binding: packet bytes), >= 20 (>= 24 with CRC) */
    uint32_t channels;                                            /**< channels 0..channels-1 exist; 1..16, 0 = default 4 */
    uint32_t max_message;                                         /**< largest payload received and sent, 1..65535, 0 = default 1024 */
    /** @{ */ uint32_t rx_slots, tx_slots; /**< reassembly and transmit slots, 1..255 each; 0 = default 2 */ /** @} */
    uint32_t max_calls;   /**< entries in each of two call tables, 1..255; 0 = default 4 */
    uint32_t frag_window; /**< fragments the peer may have outstanding, 1..255; 0 = default 8 */
    /** @{ */ uint32_t ack_timeout_ms, retries, reassembly_timeout_ms; /**< 0 = default (400 ms and 5, 2000 ms and 2 when both RELIABLE; 3000 ms) */ /** @} */
    uint32_t setup_timeout_ms; /**< 0 = default 10000 */
    uint32_t names_count;      /**< entries in this side's name table, 0..12256 */
    uint32_t names_digest;     /**< digest of the whole table */
    uint32_t schema_digest;    /**< digest of this side's payload schemas */
    uint32_t codecs_len;       /**< 1..8 */
    uint32_t reserved;         /**< zero; keeps the count of uint32_t members even */
    /* appended in ABI 1.1; a caller whose struct_size ends before a field gets its default */
    uint32_t stream_window; /**< W of spec.md section 3.4: 0 (default) = no streaming, else 1..TPP_LINK_STREAM_WINDOW_MAX (at most 15) */
    uint32_t reserved2;     /**< zero; keeps the count of uint32_t members even */
    int32_t (*on_item)(void *user, const tpp_link_item *it);  /**< an ITEM arrived (callee); the result becomes the ACK status, as on_message's */
    int32_t (*on_ritem)(void *user, const tpp_link_item *it); /**< an RITEM arrived (caller); the result becomes the ACK status */
    /* appended in ABI 1.4 (call tracing, trace.h); a caller whose struct_size ends before a field gets none; ignored by a core built without TPP_LINK_TRACE */
    void (*on_trace)(void *user, const tpp_link_trace *e); /**< a trace event; NULL: none; runs in the in-callback state and must not block */
    void *trace_user;                                      /**< passed to on_trace, apart from user */
    uint32_t trace_mask;                                   /**< TPP_LINK_TRACE_* groups; 0: no event (TPP_LINK_TRACE_DEFAULT is session and calls) */
    uint32_t reserved3;                                    /**< zero (checked only by a core built with the option); keeps the count of uint32_t members even */
} tpp_link_config;

/** Arguments of tpp_link_publish. The payload is copied before the call returns. */
typedef struct tpp_link_publish_args {
    /** @{ */ uint32_t struct_size, abi_version; /**< sizeof and TPP_LINK_ABI_VERSION, written by the caller */ /** @} */
    const uint8_t *payload;                                                                                     /**< copied before the call returns */
    void *user;                                                                                                 /**< passed to on_result */
    void (*on_result)(void *user, const tpp_link_result *r); /**< may be NULL: the final result of an acknowledged publish */
    /** @{ */ uint32_t channel, id, flags; /**< channel 1..channels-1; id 32..; TPP_LINK_PUB_ACK or 0 */ /** @} */
    uint32_t payload_len;                                                                                /**< bytes at payload */
} tpp_link_publish_args;

/** Arguments of tpp_link_call. The payload is copied before the call returns. */
typedef struct tpp_link_call_args {
    /** @{ */ uint32_t struct_size, abi_version; /**< sizeof and TPP_LINK_ABI_VERSION, written by the caller */ /** @} */
    const uint8_t *payload;                                                                                     /**< copied before the call returns */
    void *user;                                                                                                 /**< passed to on_result */
    /// runs exactly once for every accepted call (with the reply's status, DEADLINE_EXCEEDED, UNAVAILABLE, or CANCELLED inside tpp_link_cancel)
    void (*on_result)(void *user, const tpp_link_result *r);
    /** @{ */ uint32_t channel, id; /**< channel 1..channels-1; id 32 and up */ /** @} */
    uint32_t deadline_ms;                                                       /**< 1..2097151, mandatory, counted from this call */
    uint32_t payload_len;                                                       /**< bytes at payload */
} tpp_link_call_args;

/** What tpp_link_get_peer_info reports about the session and the peer. */
typedef struct tpp_link_peer_info {
    /** @{ */ uint32_t struct_size, abi_version; /**< the caller's sizeof on input, the bytes filled on output */ /** @} */
    /** @{ */ uint32_t state, version; /**< TPP_LINK_STATE_*; agreed link version (0 if none) */                  /** @} */
    /** @{ */ uint32_t peer_max_packet, peer_max_message, peer_frag_window;
    /**< the peer's largest packet, largest message and fragment window, from its HELLO */ /** @} */
    uint32_t agreed_names;                                                                 /**< usable ids are 32..31+agreed_names; 0 when the names differ */
    uint32_t schemas_equal;                                                                /**< 1 when the schema digests are equal */
    /** @{ */ int32_t tx_codec, rx_codec; /**< codec id used in each direction, -1 for none */ /** @} */
    uint32_t reserved;                                                                         /**< zero; keeps the count of uint32_t members even */
    /* appended in ABI 1.1; a caller whose struct_size ends before a field does not get it */
    /// the peer's W of spec.md section 3.4 (0 = it has no streaming); 0 until its HELLO was seen, and always 0 in a build without streaming
    uint32_t stream_window;
    uint32_t reserved2; /**< zero; keeps the count of uint32_t members even */
} tpp_link_peer_info;

/** Event counts (spec.md section 3.6); uint32_t, wrap around, never reset by Link. */
typedef struct tpp_link_counters {
    /** @{ */ uint32_t struct_size, abi_version; /**< the caller's sizeof on input, the bytes filled on output */ /** @} */
    /** @{ */ uint32_t packets_in, packets_out, retransmits, sessions_opened, sessions_lost;
    /**< packets taken and sent, retransmissions, sessions opened and lost */ /** @} */
    /** @{ */ uint32_t would_block, calls_expired, handler_bad_result;
    /**< sends answered WOULD_BLOCK, calls ended by their deadline, handler results that were not a status */ /** @} */
    /** @{ */ /** One counter per drop reason of spec.md section 3.6, in that order: */
    uint32_t drop_bad_format, drop_bad_type, drop_reserved_flag, drop_truncated, drop_bad_varint, drop_bad_fragment;
    uint32_t drop_bad_hello, drop_crc, drop_cobs, drop_frame_too_long, drop_empty_frame, drop_oversize, drop_not_established;
    uint32_t drop_stale_seq, drop_gap, drop_no_slot, drop_no_channel, drop_unsolicited_ack, drop_bad_ack, drop_protocol; /** @} */
    /** @{ */                                                                               /** A refused message, counted whether or not an ACK was sent: */
    uint32_t refused_not_open, refused_unknown_id, refused_unsupported, refused_no_handler; /** @} */
    /** @{ */ uint32_t refused_malformed, refused_too_large, refused_busy; /**< refused because malformed, too large for the buffers, or busy */ /** @} */
    uint32_t reserved; /**< zero; keeps the count of uint32_t members even */
} tpp_link_counters;

#if UINTPTR_MAX == 0xFFFFFFFFFFFFFFFFu
TPP_LINK_STATIC_ASSERT(sizeof(tpp_link_config) == 184, "config is 184 bytes on 64 bits");
TPP_LINK_STATIC_ASSERT(sizeof(tpp_link_item) == 40, "item is 40 bytes on 64 bits");
TPP_LINK_STATIC_ASSERT(sizeof(tpp_link_message) == 40, "message is 40 bytes on 64 bits");
TPP_LINK_STATIC_ASSERT(sizeof(tpp_link_request) == 48, "request is 48 bytes on 64 bits");
TPP_LINK_STATIC_ASSERT(sizeof(tpp_link_result) == 40, "result is 40 bytes on 64 bits");
TPP_LINK_STATIC_ASSERT(sizeof(tpp_link_event) == 32, "event is 32 bytes on 64 bits");
TPP_LINK_STATIC_ASSERT(sizeof(tpp_link_publish_args) == 48, "publish_args is 48 bytes on 64 bits");
TPP_LINK_STATIC_ASSERT(sizeof(tpp_link_call_args) == 48, "call_args is 48 bytes on 64 bits");
#elif UINTPTR_MAX == 0xFFFFFFFFu
TPP_LINK_STATIC_ASSERT(sizeof(tpp_link_config) == 140, "config is 140 bytes on 32 bits");
TPP_LINK_STATIC_ASSERT(sizeof(tpp_link_item) == 32, "item is 32 bytes on 32 bits");
TPP_LINK_STATIC_ASSERT(sizeof(tpp_link_message) == 32, "message is 32 bytes on 32 bits");
TPP_LINK_STATIC_ASSERT(sizeof(tpp_link_request) == 40, "request is 40 bytes on 32 bits");
TPP_LINK_STATIC_ASSERT(sizeof(tpp_link_result) == 32, "result is 32 bytes on 32 bits");
TPP_LINK_STATIC_ASSERT(sizeof(tpp_link_event) == 28, "event is 28 bytes on 32 bits");
TPP_LINK_STATIC_ASSERT(sizeof(tpp_link_publish_args) == 36, "publish_args is 36 bytes on 32 bits");
TPP_LINK_STATIC_ASSERT(sizeof(tpp_link_call_args) == 36, "call_args is 36 bytes on 32 bits");
#endif
TPP_LINK_STATIC_ASSERT(sizeof(tpp_link_peer_info) == 56, "peer_info is 56 bytes on every target (48 in ABI 1.0)");
TPP_LINK_STATIC_ASSERT(sizeof(tpp_link_counters) == 152, "counters is 152 bytes on every target");

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_LINK_TYPES_H_ */
