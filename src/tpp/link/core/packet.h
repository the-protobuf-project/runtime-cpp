/**
 * @file packet.h
 * Packet and message-header encode and decode (spec.md section 3 and 7.1): varints, HELLO, DATA, ACK. Pure functions over
 * bytes; they touch no state. A parse that fails returns TPP_LINK_E_INVALID_ARGUMENT and names the reason in out->drop
 * (a TPP_LINK_C_* counter id); a stub returns TPP_LINK_E_UNSUPPORTED.
 */
#ifndef TPP_LINK_CORE_PACKET_H_
#define TPP_LINK_CORE_PACKET_H_

#include <stdint.h>

#include "tpp/link.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Packet types (control byte bits 5-4). */
enum { TPP_LINK_PT_HELLO = 0, TPP_LINK_PT_DATA = 1, TPP_LINK_PT_ACK = 2 };

/** Flag bits of the control byte: FRAG and ACKREQ (DATA), PROGRESS (ACK), E (HELLO). */
enum { TPP_LINK_PF_FRAG = 1, TPP_LINK_PF_ACKREQ = 2, TPP_LINK_PF_PROGRESS = 1, TPP_LINK_PF_E = 1 };

/** Message kinds on channels 1..15 and control opcodes on channel 0 (the kind nibble). */
enum {
    TPP_LINK_KIND_PUBLISH = 0, TPP_LINK_KIND_REQUEST = 1, TPP_LINK_KIND_REPLY = 2, TPP_LINK_KIND_CANCEL = 3,
    TPP_LINK_OP_SETUP = 0, TPP_LINK_OP_PING = 1, TPP_LINK_OP_CLOSE = 2
};

/** Final ACK statuses (spec.md section 3.3). 8..15 are reserved. */
enum {
    TPP_LINK_AS_OK = 0, TPP_LINK_AS_BUSY = 1, TPP_LINK_AS_TOO_LARGE = 2, TPP_LINK_AS_UNKNOWN_ID = 3,
    TPP_LINK_AS_UNSUPPORTED = 4, TPP_LINK_AS_NOT_OPEN = 5, TPP_LINK_AS_NO_HANDLER = 6, TPP_LINK_AS_MALFORMED = 7
};

/** One parsed packet. Pointers point into the buffer that was parsed; nothing is copied. */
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

/** A parsed message header (spec.md section 7.1). size is the number of header bytes. */
typedef struct tpp_link_msg_head {
    uint32_t deadline_ms;              /* REQUEST */
    uint16_t id, call_id;              /* PUBLISH, REQUEST: id; REQUEST, REPLY, CANCEL: call_id */
    uint8_t kind, status, size;        /* status: REPLY */
} tpp_link_msg_head;

/** Writes value as a minimal varint (7 bits per byte, low group first); *used is the byte count. BUFFER_TOO_SMALL if cap is short. */
int32_t tpp_link_varint_put(uint32_t value, uint8_t *out, uint32_t cap, uint32_t *used);

/** Reads a varint of at most max_bytes bytes; INVALID_ARGUMENT when not minimal or cut off; *used is the byte count. */
int32_t tpp_link_varint_get(const uint8_t *in, uint32_t len, uint32_t max_bytes, uint32_t *value, uint32_t *used);

/** Parses one packet (spec.md section 3.5 step 5): control byte, fields, ranges. Drops are named in out->drop. */
int32_t tpp_link_pkt_parse(const uint8_t *buf, uint32_t len, tpp_link_pkt *out);

/** Parses the message header of kind at the start of body (spec.md section 7.1); INVALID_ARGUMENT means MALFORMED. */
int32_t tpp_link_pkt_head(uint32_t kind, const uint8_t *body, uint32_t len, tpp_link_msg_head *out);

/** Writes an 18-byte HELLO from p (type, flags E, my_nonce, echo_nonce, max_packet, max_message, frag_window, capabilities, names_count). */
int32_t tpp_link_pkt_put_hello(const tpp_link_pkt *p, uint8_t *out, uint32_t cap, uint32_t *len);

/**
 * Writes a DATA packet: control, channel and kind, seq, then offset (and total_len at offset 0) if FRAG, then h (NULL when the
 * packet has no message header), then p->body for p->body_len bytes.
 */
int32_t tpp_link_pkt_put_data(const tpp_link_pkt *p, const tpp_link_msg_head *h, uint8_t *out, uint32_t cap, uint32_t *len);

/** Writes a final ACK (3 bytes) or, with PROGRESS, a progress ACK (3 bytes and the offset varint). */
int32_t tpp_link_pkt_put_ack(const tpp_link_pkt *p, uint8_t *out, uint32_t cap, uint32_t *len);

/** Bytes of payload that fit in a DATA packet of size packet_size at offset, given the header bytes head_size (spec.md section 6.1). */
int32_t tpp_link_pkt_room(uint32_t packet_size, uint32_t offset, uint32_t head_size, uint32_t *room);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_CORE_PACKET_H_ */
