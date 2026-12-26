/**
 * @file cobs.c
 * Stub of the cobs module: every function returns TPP_LINK_E_UNSUPPORTED until the core is written (see cobs.h).
 */
#include "tpp/link/frame/cobs.h"

#include "tpp/link/core/mem.h"

int32_t tpp_link_cobs_encode(const uint8_t *in, uint32_t len, uint8_t *out, uint32_t cap, uint32_t *out_len) {
    /* TODO(core): Encodes len bytes (the packet, then the CRC trailer when there is one) into out, canonical form... */
    TPP_LINK_UNUSED(in);
    TPP_LINK_UNUSED(len);
    TPP_LINK_UNUSED(out);
    TPP_LINK_UNUSED(cap);
    TPP_LINK_UNUSED(out_len);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_cobs_decode(const uint8_t *in, uint32_t len, uint8_t *out, uint32_t cap, uint32_t *out_len) {
    /* TODO(core): Decodes one frame (no delimiter, len >= 1). */
    TPP_LINK_UNUSED(in);
    TPP_LINK_UNUSED(len);
    TPP_LINK_UNUSED(out);
    TPP_LINK_UNUSED(cap);
    TPP_LINK_UNUSED(out_len);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_cobs_stream_push(tpp_link_decoder *d, uint8_t *buf, uint32_t fmax, uint8_t byte, uint32_t *result) {
    /* TODO(core): Feeds one byte of a stream (spec.md section 4.4). */
    TPP_LINK_UNUSED(d);
    TPP_LINK_UNUSED(buf);
    TPP_LINK_UNUSED(fmax);
    TPP_LINK_UNUSED(byte);
    TPP_LINK_UNUSED(result);
    return TPP_LINK_E_UNSUPPORTED;
}
