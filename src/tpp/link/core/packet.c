/**
 * @file packet.c
 * Stub of the packet module: every function returns TPP_LINK_E_UNSUPPORTED until the core is written (see packet.h).
 */
#include "tpp/link/core/packet.h"

#include "tpp/link/core/mem.h"

int32_t tpp_link_varint_put(uint32_t value, uint8_t *out, uint32_t cap, uint32_t *used) {
    /* TODO(core): Writes value as a minimal varint (7 bits per byte, low group first); *used is the byte count. */
    TPP_LINK_UNUSED(value);
    TPP_LINK_UNUSED(out);
    TPP_LINK_UNUSED(cap);
    TPP_LINK_UNUSED(used);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_varint_get(const uint8_t *in, uint32_t len, uint32_t max_bytes, uint32_t *value, uint32_t *used) {
    /* TODO(core): Reads a varint of at most max_bytes bytes; INVALID_ARGUMENT when not minimal or cut off; *used is... */
    TPP_LINK_UNUSED(in);
    TPP_LINK_UNUSED(len);
    TPP_LINK_UNUSED(max_bytes);
    TPP_LINK_UNUSED(value);
    TPP_LINK_UNUSED(used);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_pkt_parse(const uint8_t *buf, uint32_t len, tpp_link_pkt *out) {
    /* TODO(core): Parses one packet (spec.md section 3.5 step 5): control byte, fields, ranges. */
    TPP_LINK_UNUSED(buf);
    TPP_LINK_UNUSED(len);
    TPP_LINK_UNUSED(out);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_pkt_head(uint32_t kind, const uint8_t *body, uint32_t len, tpp_link_msg_head *out) {
    /* TODO(core): Parses the message header of kind at the start of body (spec.md section 7.1); INVALID_ARGUMENT means... */
    TPP_LINK_UNUSED(kind);
    TPP_LINK_UNUSED(body);
    TPP_LINK_UNUSED(len);
    TPP_LINK_UNUSED(out);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_pkt_put_hello(const tpp_link_pkt *p, uint8_t *out, uint32_t cap, uint32_t *len) {
    /* TODO(core): Writes an 18-byte HELLO from p (type, flags E, my_nonce, echo_nonce, max_packet, max_message... */
    TPP_LINK_UNUSED(p);
    TPP_LINK_UNUSED(out);
    TPP_LINK_UNUSED(cap);
    TPP_LINK_UNUSED(len);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_pkt_put_data(const tpp_link_pkt *p, const tpp_link_msg_head *h, uint8_t *out, uint32_t cap,
                              uint32_t *len) {
    /* TODO(core): Writes a DATA packet: control, channel and kind, seq, then offset (and total_len at offset 0) if... */
    TPP_LINK_UNUSED(p);
    TPP_LINK_UNUSED(h);
    TPP_LINK_UNUSED(out);
    TPP_LINK_UNUSED(cap);
    TPP_LINK_UNUSED(len);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_pkt_put_ack(const tpp_link_pkt *p, uint8_t *out, uint32_t cap, uint32_t *len) {
    /* TODO(core): Writes a final ACK (3 bytes) or, with PROGRESS, a progress ACK (3 bytes and the offset varint). */
    TPP_LINK_UNUSED(p);
    TPP_LINK_UNUSED(out);
    TPP_LINK_UNUSED(cap);
    TPP_LINK_UNUSED(len);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_pkt_room(uint32_t packet_size, uint32_t offset, uint32_t head_size, uint32_t *room) {
    /* TODO(core): Bytes of payload that fit in a DATA packet of size packet_size at offset, given the header bytes... */
    TPP_LINK_UNUSED(packet_size);
    TPP_LINK_UNUSED(offset);
    TPP_LINK_UNUSED(head_size);
    TPP_LINK_UNUSED(room);
    return TPP_LINK_E_UNSUPPORTED;
}
