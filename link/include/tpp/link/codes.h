// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/include/tpp/link/codes.h
 * Link public constants: ABI version, result codes, transport facts, states, codec ids,
 * statuses, event codes. A value never changes and is never reused (api.md section 3,
 * rule 3). Included by tpp/link.h.
 * @ingroup link_abi */
#ifndef TPP_LINK_LINK_CODES_H_
#define TPP_LINK_LINK_CODES_H_

#include <stdint.h>

/** ABI version of this header, (major << 16) | minor. 1.1 appended the streaming fields
 * to tpp_link_config and tpp_link_event and the streaming functions; 1.2 added
 * tpp_link_now_ms; 1.3 added tpp_link_conn_wake, the wake member of tpp_link_conn_hooks
 * and the wake_signal member of the options of the UDP, serial and memory drivers
 * (drivers/conn/conn.h); 1.4 appended on_trace, trace_user, trace_mask and reserved3 to
 * tpp_link_config and added tpp/link/trace.h (call tracing; the fields are ignored by a
 * core built without TPP_LINK_TRACE). */
#define TPP_LINK_ABI_VERSION 0x00010004u
/** The memory given to tpp_link_init must be aligned to this many bytes. */
#define TPP_LINK_ALIGN 8u
/** Designated initialisers of struct_size and abi_version for a public struct T. */
#define TPP_LINK_HEAD(T) .struct_size = sizeof(T), .abi_version = TPP_LINK_ABI_VERSION

#if defined(__cplusplus)
/** A compile-time assertion that works in C11, C17, C23 and C++. */
#define TPP_LINK_STATIC_ASSERT(cond, msg) static_assert(cond, msg)
#elif defined(__STDC_VERSION__) && __STDC_VERSION__ >= 202311L
/** A compile-time assertion that works in C11, C17, C23 and C++. */
#define TPP_LINK_STATIC_ASSERT(cond, msg) static_assert(cond, msg)
#else
/** A compile-time assertion that works in C11, C17, C23 and C++. */
#define TPP_LINK_STATIC_ASSERT(cond, msg) _Static_assert(cond, msg)
#endif

/* ---- results: int32_t, never change value; callbacks return the same codes ---- */
/** Done (as a callback result: accepted). */
#define TPP_LINK_OK 0
/** No free slot or entry, or an acknowledged message already in flight; retry after
 * TPP_LINK_EV_CAN_SEND. */
#define TPP_LINK_E_WOULD_BLOCK (-1)
/** Null, bad length, bad channel, unknown flag, deadline out of range. */
#define TPP_LINK_E_INVALID_ARGUMENT (-2)
/** The init memory, or the poll_send buffer, is smaller than needed. */
#define TPP_LINK_E_BUFFER_TOO_SMALL (-3)
/** struct_size too small or another major version. */
#define TPP_LINK_E_ABI_MISMATCH (-4)
/** Not allowed now: called inside a callback, or wrong state. */
#define TPP_LINK_E_BAD_STATE (-5)
/** The session is not OPEN (channel 0 needs only ESTABLISHED). */
#define TPP_LINK_E_NOT_OPEN (-6)
/** Id not usable: above the agreed count, reserved, retired, or the names differ. */
#define TPP_LINK_E_UNKNOWN_ID (-7)
/** Payload above the peer's max_message or the own slot size. */
#define TPP_LINK_E_TOO_LARGE (-8)
/** No codec in common with the peer (a message with a non-empty payload only). */
#define TPP_LINK_E_NO_CODEC (-9)
/** No such call (never issued, finished, cancelled, expired, already answered, or the
 * session was lost). */
#define TPP_LINK_E_NOT_FOUND (-10)
/** As a handler result: refused now; the peer may send it again. */
#define TPP_LINK_E_BUSY (-11)
/** As a handler result: nobody handles this id. */
#define TPP_LINK_E_NO_HANDLER (-12)
/**
 * As a handler result: kind or feature not supported. From a driver factory
 * (link/drivers/conn): the transport lacks a fact the configuration needs, or cannot
 * carry the unit size asked for; the missing TPP_LINK_T_* bits go where the options say.
 */
#define TPP_LINK_E_UNSUPPORTED (-13)
/** From a driver factory (link/drivers/conn): the operating system refused to open the
 * transport; the driver keeps errno. */
#define TPP_LINK_E_IO (-14)

/* ---- constants ---- */
/** Transport fact: units arrive whole or not at all. */
#define TPP_LINK_T_BOUNDARIES 0x1u
/** Transport fact: corrupt units are not delivered. */
#define TPP_LINK_T_INTEGRITY 0x2u
/** Transport fact: never delivers a unit after a later one. */
#define TPP_LINK_T_ORDERED 0x4u
/** Transport fact: while connected, every unit arrives. */
#define TPP_LINK_T_RELIABLE 0x8u
/** Publish flag: acknowledged (the default is best effort). */
#define TPP_LINK_PUB_ACK 0x1u
/** Session state returned by tpp_link_get_state: closed. */
#define TPP_LINK_STATE_CLOSED 0
/** Session state: the handshake is running. */
#define TPP_LINK_STATE_HELLO 1
/** Session state: alive but control only. */
#define TPP_LINK_STATE_ESTABLISHED 2
/** Session state: application channels work. */
#define TPP_LINK_STATE_OPEN 3
/** Codec id: raw bytes; 128..255 are private. */
#define TPP_LINK_CODEC_RAW 0
/** Codec id: Protocol Buffers. */
#define TPP_LINK_CODEC_PROTOBUF 1
/** Codec id: FlatBuffers. */
#define TPP_LINK_CODEC_FLATBUFFERS 2
/** Codec id: Cap'n Proto. */
#define TPP_LINK_CODEC_CAPNP 3
/** Codec id: CBOR. */
#define TPP_LINK_CODEC_CBOR 4
/** Codec id: JSON. */
#define TPP_LINK_CODEC_JSON 5
/** First static id (table position 1). */
#define TPP_LINK_FIRST_ID 32
/** Hard upper bound of the channels setting. */
#define TPP_LINK_MAX_CHANNELS 16
/** Result of tpp_link_next_deadline: no timer is running. */
#define TPP_LINK_NO_DEADLINE UINT64_MAX

/* ---- call statuses: google.rpc.Code numbers 0..16; Link itself produces 1..4, 8, 9
 * and 12..14, a callee may answer any ---- */
/** Status: the caller cancelled. */
#define TPP_LINK_STATUS_CANCELLED 1
/** Status: a REPLY carried a status of 17..255 (reserved). */
#define TPP_LINK_STATUS_UNKNOWN 2
/** Status: the peer found the request too large or malformed. */
#define TPP_LINK_STATUS_INVALID_ARGUMENT 3
/** Status: no reply before the deadline. */
#define TPP_LINK_STATUS_DEADLINE_EXCEEDED 4
/** Status: a callee's own answer: what was asked for does not exist (google.rpc.Code 5).
 */
#define TPP_LINK_STATUS_NOT_FOUND 5
/** Status: a callee's own answer: the caller may not do this (google.rpc.Code 7). */
#define TPP_LINK_STATUS_PERMISSION_DENIED 7
/** Status: the peer stayed BUSY. */
#define TPP_LINK_STATUS_RESOURCE_EXHAUSTED 8
/** Status: the peer answered NOT_OPEN. */
#define TPP_LINK_STATUS_FAILED_PRECONDITION 9
/** Status: a callee's own answer: a value past the valid range (google.rpc.Code 11). */
#define TPP_LINK_STATUS_OUT_OF_RANGE 11
/** Status: the peer has an unknown id, no handler, or does not support it. */
#define TPP_LINK_STATUS_UNIMPLEMENTED 12
/** Status: the peer's final ACK status was 8..15 (reserved). */
#define TPP_LINK_STATUS_INTERNAL 13
/** Status: the session was lost. */
#define TPP_LINK_STATUS_UNAVAILABLE 14
/** Status: a callee's own answer: the caller is not known to it (google.rpc.Code 16). */
#define TPP_LINK_STATUS_UNAUTHENTICATED 16
/** The longest reason of a failure: the detail of a REPLY whose status is not 0, short
 * UTF-8 text (tpp_link_reply, Reply::fail). */
#define TPP_LINK_MAX_REASON 64u

/* ---- event codes (tpp_link_event.code); arg is described per code ---- */
/** Event: the session is OPEN; arg = agreed id count. */
#define TPP_LINK_EV_OPEN 1
/** Event: session lost; arg = a TPP_LINK_LOST_* reason. Not raised by tpp_link_close. */
#define TPP_LINK_EV_LOST 2
/** Event: a transmit slot, a channel's in-flight position or a call-table entry is free
 * again after a send returned WOULD_BLOCK; carries no argument (arg is 0), spec.md
 * section 6.7. */
#define TPP_LINK_EV_CAN_SEND 3
/** Event: the name tables differ, no application id is usable. Not raised when a table is
 * empty. */
#define TPP_LINK_EV_NAMES_DIFFER 4
/** Event: the schema digests differ; Link continues, the application decides. */
#define TPP_LINK_EV_SCHEMAS_DIFFER 5
/** Event: no common link version (once per peer nonce); Link stays in HELLO. */
#define TPP_LINK_EV_INCOMPATIBLE 6
/** Event: no common codec (NO_COMMON_CODEC); raised once and carries no argument (arg is
 * 0), spec.md section 9.2. */
#define TPP_LINK_EV_NO_CODEC 7
/** Event: ESTABLISHED but never OPEN: a SETUP was refused; arg = the final status (2, 4
 * or 7). */
#define TPP_LINK_EV_NOT_OPEN 8
/** Event: the caller cancelled a call being served; arg = call_id. */
#define TPP_LINK_EV_CALL_CANCELLED 9
/** Event: the deadline of a call being served passed; arg = call_id; the entry is freed.
 */
#define TPP_LINK_EV_CALL_EXPIRED 10
/** Event (ABI 1.1): the caller closed the request stream of a call being served with its
 * END; arg = call_id (spec.md section 7.3). */
#define TPP_LINK_EV_REQUEST_END 11
/** Event (ABI 1.1): an RITEM or a GRANT of a call being served ended with a final status
 * other than OK (a BUSY after its 9th send); arg = call_id, arg2 = the call status of
 * spec.md section 7.5 (TPP_LINK_STATUS_*). The entry stays; the application decides,
 * normally with tpp_link_reply. */
#define TPP_LINK_EV_STREAM_FAILED 12
/** Lost reason: retries exhausted. */
#define TPP_LINK_LOST_RETRIES 1
/** Lost reason: the peer sent CLOSE. */
#define TPP_LINK_LOST_CLOSE 2
/** Lost reason: the peer's nonce changed. */
#define TPP_LINK_LOST_PEER_RESTART 3
/** Lost reason: tpp_link_transport_down was called. */
#define TPP_LINK_LOST_TRANSPORT_DOWN 4
/** Lost reason: ESTABLISHED but not OPEN after setup_timeout_ms. A local close has no
 * code (no EV_LOST). */
#define TPP_LINK_LOST_SETUP_TIMEOUT 5
/** Lost reason: tpp_link_set_mtu made the usable packet size smaller than the packet size
 * of a message in flight; the session is lost inside that call (spec.md section 4.2). */
#define TPP_LINK_LOST_MTU 6

#endif /* TPP_LINK_LINK_CODES_H_ */
