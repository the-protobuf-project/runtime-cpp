// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/src/tpp/link/core/packet/packet.h
 * Packet and message-header encode and decode (spec.md section 3 and 7.1): varints, HELLO, DATA, ACK. Pure functions over
 * bytes; they touch no state, never read or write outside the given buffers and never allocate. A parse that fails returns
 * TPP_LINK_E_INVALID_ARGUMENT and names the reason in out->drop (a TPP_LINK_C_* counter id of events.h, which this header
 * includes for that reason). A builder returns TPP_LINK_E_INVALID_ARGUMENT for a field that has no wire form,
 * TPP_LINK_E_BUFFER_TOO_SMALL when cap is short (then *len is the size needed, and the bytes below cap are unspecified).
 * Implemented in packet.c (varints, message header), packet_parse.c (parse) and packet_put.c (builders, room).
 * @ingroup link_packet */
#ifndef TPP_LINK_CORE_PACKET_H_
#define TPP_LINK_CORE_PACKET_H_

#include <stdint.h>

#include "tpp/link.h"
#include "tpp/link/core/events/events.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Packet types (control byte bits 5-4). */
enum { TPP_LINK_PT_HELLO = 0, TPP_LINK_PT_DATA = 1, TPP_LINK_PT_ACK = 2, TPP_LINK_PT_SEALED = 3 /* only a required side of a build with security accepts it (spec.md section 3.7) */ };

/** Flag bits of the control byte: FRAG and ACKREQ (DATA), PROGRESS (ACK), E (HELLO). */
enum { TPP_LINK_PF_FRAG = 1, TPP_LINK_PF_ACKREQ = 2, TPP_LINK_PF_PROGRESS = 1, TPP_LINK_PF_E = 1 };

/** Message kinds on channels 1..15 and control opcodes on channel 0 (the kind nibble). */
enum {
    TPP_LINK_KIND_PUBLISH = 0, TPP_LINK_KIND_REQUEST = 1, TPP_LINK_KIND_REPLY = 2, TPP_LINK_KIND_CANCEL = 3,
    TPP_LINK_KIND_ITEM = 4, TPP_LINK_KIND_END = 5, TPP_LINK_KIND_RITEM = 6, TPP_LINK_KIND_GRANT = 7, TPP_LINK_KIND_RGRANT = 8,
    TPP_LINK_OP_SETUP = 0, TPP_LINK_OP_PING = 1, TPP_LINK_OP_CLOSE = 2,
    TPP_LINK_OP_SECURE = 3             /* the handshake message of a required side (spec.md section 10.3); an off side answers it UNSUPPORTED */
};

/** Final ACK statuses (spec.md section 3.3). 8..15 are reserved. */
enum {
    TPP_LINK_AS_OK = 0, TPP_LINK_AS_BUSY = 1, TPP_LINK_AS_TOO_LARGE = 2, TPP_LINK_AS_UNKNOWN_ID = 3,
    TPP_LINK_AS_UNSUPPORTED = 4, TPP_LINK_AS_NOT_OPEN = 5, TPP_LINK_AS_NO_HANDLER = 6, TPP_LINK_AS_MALFORMED = 7,
    TPP_LINK_AS_AUTH = 8               /* only the answer to a SECURE message of a build with security (spec.md section 10.3) */
};

/**
 * One parsed packet, or the fields of one to build. Pointers point into the buffer that was parsed; nothing is copied.
 * A parsed DATA packet has body = everything after the fixed part, offset and total_len (the message header, then the
 * payload; tpp_link_pkt_head reads the header); offset and total_len are 0 when not FRAG, total_len is 0 at offset above 0.
 * To build DATA, body is the payload only (the header is given as h), flags are FRAG and ACKREQ, and type is not read.
 */
typedef struct tpp_link_pkt {
    const uint8_t *body;               /* DATA: the bytes after the fixed part, offset and total_len */
    uint32_t body_len;                 /* bytes at body */
    uint32_t offset, total_len;        /* DATA FRAG: offset and (offset 0 only) total_len; ACK PROGRESS: offset */
    uint32_t my_nonce, echo_nonce;     /* HELLO */
    uint16_t max_packet, max_message, names_count;  /* HELLO */
    uint8_t type, flags, channel, kind;  /* kind: DATA kind nibble */
    uint8_t seq, status;               /* status: ACK status nibble */
    uint8_t versions, frag_window, capabilities;    /* HELLO */
    uint8_t drop;                      /* set on failure: the TPP_LINK_C_* counter of the drop reason */
} tpp_link_pkt;

/** A parsed message header (spec.md section 7.1). size is the number of header bytes. A header of an END, GRANT or RGRANT with payload bytes after it is an error. */
typedef struct tpp_link_msg_head {
    uint32_t deadline_ms;              /* REQUEST */
    uint16_t id, call_id;              /* PUBLISH, REQUEST: id; REQUEST, REPLY, CANCEL: call_id */
    uint8_t kind, status, size;        /* status: REPLY */
    uint8_t limit;                     /* GRANT, RGRANT */
} tpp_link_msg_head;

/** Writes value as a minimal varint (7 bits per byte, low group first); *used is the byte count (the size needed on BUFFER_TOO_SMALL). */
int32_t tpp_link_varint_put(uint32_t value, uint8_t *out, uint32_t cap, uint32_t *used);

/**
 * Reads a varint of at most max_bytes (1..5) bytes; INVALID_ARGUMENT when not minimal, longer than max_bytes, above 32 bits or
 * cut off by len; *used is the byte count. Ranges are the caller's check.
 */
int32_t tpp_link_varint_get(const uint8_t *in, uint32_t len, uint32_t max_bytes, uint32_t *value, uint32_t *used);

/**
 * Parses one packet (spec.md section 3.5 steps 2 and 5): format, type, flags, fixed part, varints, ranges. out is cleared first.
 * The order inside DATA and ACK: reserved flags, TRUNCATED (fixed part), reserved status of a progress ACK, then each varint
 * (TRUNCATED if the input ends inside it, BAD_VARINT if not minimal, too long or out of range), BAD_FRAGMENT for a
 * continuation with no payload byte. len 0 is TRUNCATED. A HELLO is checked against the ranges of section 3.4 (BAD_HELLO);
 * a HELLO with its own nonce, the size limit (OVERSIZE) and the message-level checks are the caller's.
 */
int32_t tpp_link_pkt_parse(const uint8_t *buf, uint32_t len, tpp_link_pkt *out);

/**
 * Parses the message header of kind at the start of body (spec.md section 7.1); INVALID_ARGUMENT means MALFORMED (cut off,
 * not minimal, too long, id, call_id or deadline 0, bytes after a CANCEL header). A kind above 3 is TPP_LINK_E_UNSUPPORTED, and above 8 when TPP_LINK_STREAMING is 1 (the kinds 4 to 8 are parsed then; whether this side answers them is the caller's rule).
 * len is all the bytes of body; out->size is the header length.
 */
int32_t tpp_link_pkt_head(uint32_t kind, const uint8_t *body, uint32_t len, tpp_link_msg_head *out);

/** Writes an 18-byte HELLO from p (flags E, versions, my_nonce, echo_nonce, max_packet, max_message, frag_window, capabilities bit 0 and bits 7-4, names_count); fields outside section 3.4 are INVALID_ARGUMENT. */
int32_t tpp_link_pkt_put_hello(const tpp_link_pkt *p, uint8_t *out, uint32_t cap, uint32_t *len);

/**
 * Writes a DATA packet: control, channel and kind, seq, then offset (and total_len at offset 0) if FRAG, then h (NULL when the
 * packet has no message header), then p->body for p->body_len bytes.
 */
int32_t tpp_link_pkt_put_data(const tpp_link_pkt *p, const tpp_link_msg_head *h, uint8_t *out, uint32_t cap, uint32_t *len);

/** Writes a final ACK (3 bytes; status 0..7) or, with PROGRESS, a progress ACK (status 0, 3 bytes and the offset varint 1..65534). */
int32_t tpp_link_pkt_put_ack(const tpp_link_pkt *p, uint8_t *out, uint32_t cap, uint32_t *len);

/**
 * Payload bytes that fit in a fragment of a DATA packet of size packet_size whose payload starts at payload offset offset
 * (spec.md section 6.1 and X6): packet_size - 3 - length of the offset varint - head_size. head_size counts what sits between the
 * offset varint and the payload: at offset 0 the total_len varint plus the message header, above 0 it is 0.
 * INVALID_ARGUMENT (and *room 0) when not even 1 byte fits or a value is out of range.
 */
int32_t tpp_link_pkt_room(uint32_t packet_size, uint32_t offset, uint32_t head_size, uint32_t *room);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_CORE_PACKET_H_ */
