// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/frame/cobs.c
 * COBS framing (spec.md section 4.4): the canonical encoder, the decoder and the stream
 * frame splitter. With the build option TPP_LINK_STREAM 0 the three functions are stubs
 * that return TPP_LINK_E_UNSUPPORTED (nothing in the core calls them then; the tests of
 * the frame do, and are left out).
 * @ingroup link_frame */
#include "tpp/link/frame/cobs.h"

#include "tpp/link/core/mem.h"

#if TPP_LINK_STREAM

/** tpp_link_decoder.flags, bit 0: the overflow flag (state.h). */
#define COBS_OVERFLOW 0x01u
/** tpp_link_decoder.flags, bit 1: a frame was handed out and is still in buf. */
#define COBS_HANDED_OUT 0x02u

int32_t tpp_link_cobs_encode(const uint8_t *in, uint32_t len, uint8_t *out, uint32_t cap,
                             uint32_t *out_len) {
    uint32_t i = 0;
    uint32_t o = 0;
    if (out_len == NULL || (in == NULL && len != 0u) || (out == NULL && cap != 0u)) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    for (;;) {
        uint32_t run = 0;
        while (run < 254u && run < len - i && in[i + run] != 0u) {
            run++;
        }
        if (cap - o < run + 1u) { /* o <= cap always holds here */
            return TPP_LINK_E_BUFFER_TOO_SMALL;
        }
        out[o++] = (uint8_t)(run + 1u);
        if (run != 0u) {
            memcpy(&out[o], &in[i], run);
        }
        o += run;
        i += run;
        if (run == 254u) {
            if (i == len) {
                break; /* no extra block after a full run at the end */
            }
        } else if (i < len) {
            i++; /* the zero that ended the run; the loop goes on even when it was the
                    last byte */
        } else {
            break;
        }
    }
    *out_len = o;
    return TPP_LINK_OK;
}

int32_t tpp_link_cobs_decode(const uint8_t *in, uint32_t len, uint8_t *out, uint32_t cap,
                             uint32_t *out_len) {
    uint32_t i = 0;
    uint32_t o = 0;
    if (out_len == NULL || (in == NULL && len != 0u) || (out == NULL && cap != 0u)) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    while (i < len) {
        uint32_t code = in[i++];
        uint32_t n = code - 1u; /* data bytes of this block; unused when code is 0 */
        uint32_t zero;
        if (code == 0u || n > len - i) {
            return TPP_LINK_E_INVALID_ARGUMENT;
        }
        for (uint32_t k = 0; k < n;
             k++) { /* a 00 data byte is an error too (spec.md 4.4); checked before any
                       byte of the block is written */
            if (in[i + k] == 0u) {
                return TPP_LINK_E_INVALID_ARGUMENT;
            }
        }
        zero = (code < 255u && n < len - i)
                   ? 1u
                   : 0u; /* an implied 00 unless this is the last block */
        if (cap - o < n + zero) {
            return TPP_LINK_E_BUFFER_TOO_SMALL;
        }
        for (uint32_t k = 0; k < n;
             k++) { /* forward byte copy: safe when out == in (o < i always) */
            out[o++] = in[i++];
        }
        if (zero != 0u) {
            out[o++] = 0u;
        }
    }
    *out_len = o;
    return TPP_LINK_OK;
}

int32_t tpp_link_cobs_stream_push(tpp_link_decoder *d, uint8_t *buf, uint32_t fmax,
                                  uint8_t byte, uint32_t *result) {
    if (d == NULL || result == NULL || (buf == NULL && fmax != 0u)) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if ((d->flags & COBS_HANDED_OUT) != 0u) { /* the caller has read the last frame */
        d->frame_len = 0;
        d->flags = 0;
    }
    *result = TPP_LINK_STREAM_MORE;
    if (byte != 0u) {
        if (d->frame_len < fmax) {
            buf[d->frame_len] = byte;
            d->frame_len = d->frame_len + 1u;
        } else {
            d->flags |=
                COBS_OVERFLOW; /* this byte and the rest of the frame are dropped */
        }
    } else if ((d->flags & COBS_OVERFLOW) != 0u) {
        *result = TPP_LINK_STREAM_TOO_LONG;
        d->frame_len = 0;
        d->flags = 0;
    } else if (d->frame_len == 0u) {
        *result = TPP_LINK_STREAM_EMPTY;
    } else {
        *result = TPP_LINK_STREAM_FRAME;
        d->flags |= COBS_HANDED_OUT;
    }
    return TPP_LINK_OK;
}

#else

int32_t tpp_link_cobs_encode(const uint8_t *in, uint32_t len, uint8_t *out, uint32_t cap,
                             uint32_t *out_len) {
    TPP_LINK_UNUSED(in);
    TPP_LINK_UNUSED(len);
    TPP_LINK_UNUSED(out);
    TPP_LINK_UNUSED(cap);
    TPP_LINK_UNUSED(out_len);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_cobs_decode(const uint8_t *in, uint32_t len, uint8_t *out, uint32_t cap,
                             uint32_t *out_len) {
    TPP_LINK_UNUSED(in);
    TPP_LINK_UNUSED(len);
    TPP_LINK_UNUSED(out);
    TPP_LINK_UNUSED(cap);
    TPP_LINK_UNUSED(out_len);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_cobs_stream_push(tpp_link_decoder *d, uint8_t *buf, uint32_t fmax,
                                  uint8_t byte, uint32_t *result) {
    TPP_LINK_UNUSED(d);
    TPP_LINK_UNUSED(buf);
    TPP_LINK_UNUSED(fmax);
    TPP_LINK_UNUSED(byte);
    TPP_LINK_UNUSED(result);
    return TPP_LINK_E_UNSUPPORTED;
}

#endif /* TPP_LINK_STREAM */
