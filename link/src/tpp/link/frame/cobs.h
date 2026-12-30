// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/frame/cobs.h
 * COBS framing for stream bindings (spec.md section 4.4): the canonical encoder, a
 * decoder that accepts any valid input, and the byte-wise frame splitter that fills the
 * stream frame buffer. Linked only by stream bindings. Functions return TPP_LINK_OK, or
 * TPP_LINK_E_*; a NULL pointer that is needed is INVALID_ARGUMENT. Input and output of
 * the encoder must not overlap; the decoder may run in place.
 * @ingroup link_frame */
#ifndef TPP_LINK_FRAME_COBS_H_
#define TPP_LINK_FRAME_COBS_H_

#include <stdint.h>

#include "tpp/link.h"
#include "tpp/link/core/state.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Results of tpp_link_cobs_stream_push: nothing yet, a frame is in the buffer, an empty
 * frame, a frame that overflowed. */
enum {
    TPP_LINK_STREAM_MORE = 0,    /**< nothing yet */
    TPP_LINK_STREAM_FRAME = 1,   /**< a frame is in the buffer */
    TPP_LINK_STREAM_EMPTY = 2,   /**< an empty frame */
    TPP_LINK_STREAM_TOO_LONG = 3 /**< a frame that overflowed */
};

/** Fmax of spec.md section 4.4: the longest COBS frame (without the delimiter) of n
 * content bytes, n + ceil(n/254). @param n the content bytes @return Fmax */
static inline uint32_t tpp_link_cobs_fmax(uint32_t n) {
    return n + (n + 253u) / 254u;
}

/**
 * Encodes len bytes (the packet, then the CRC trailer when there is one) into out,
 * canonical form, without the delimiter. BUFFER_TOO_SMALL when cap is below the encoded
 * size (*out_len is not set then); *out_len is the encoded size. len 0 gives the 1 byte
 * 01.
 * @param in the content @param len the bytes at in @param out receives the frame
 * @param cap the bytes at out @param out_len receives the encoded size @return
 * TPP_LINK_OK, TPP_LINK_E_BUFFER_TOO_SMALL, TPP_LINK_E_INVALID_ARGUMENT, or
 * TPP_LINK_E_UNSUPPORTED with TPP_LINK_STREAM 0
 */
int32_t tpp_link_cobs_encode(const uint8_t *in, uint32_t len, uint8_t *out, uint32_t cap,
                             uint32_t *out_len);

/**
 * Decodes one frame (no delimiter, len >= 1). in and out may be the same buffer (decoding
 * in place). INVALID_ARGUMENT for a 00 byte anywhere in the input (as a code byte or as a
 * data byte of a block) or a block that runs past the end (the caller counts drop_cobs;
 * with in == out the output buffer is then partly overwritten and is not to be used);
 * BUFFER_TOO_SMALL when cap is too small (the output is never longer than len, so cap >=
 * len cannot fail that way). len 0 decodes to the empty content. in == out is allowed;
 * other overlap is not.
 * @param in the frame @param len the bytes at in @param out receives the content
 * @param cap the bytes at out @param out_len receives the content length @return
 * TPP_LINK_OK, TPP_LINK_E_INVALID_ARGUMENT, TPP_LINK_E_BUFFER_TOO_SMALL, or
 * TPP_LINK_E_UNSUPPORTED with TPP_LINK_STREAM 0
 */
int32_t tpp_link_cobs_decode(const uint8_t *in, uint32_t len, uint8_t *out, uint32_t cap,
                             uint32_t *out_len);

/**
 * Feeds one byte of a stream (spec.md section 4.4). A byte other than 0 is appended to
 * buf (capacity fmax; one more sets the overflow flag and is dropped); a 0 ends the
 * frame. *result is a TPP_LINK_STREAM_* value; on FRAME, d->frame_len bytes are in buf
 * and the decoder is ready for the next frame once the caller has read them (the next
 * push starts afresh). frame_len is 32 bits, so every fmax up to the largest frame is
 * kept as it is. INVALID_ARGUMENT for NULL d or result, or NULL buf with fmax above 0.
 * @param d the decoder state @param buf the frame buffer @param fmax the capacity of buf
 * @param byte the byte @param result receives a TPP_LINK_STREAM_* value @return
 * TPP_LINK_OK, TPP_LINK_E_INVALID_ARGUMENT, or TPP_LINK_E_UNSUPPORTED with
 * TPP_LINK_STREAM 0
 */
int32_t tpp_link_cobs_stream_push(tpp_link_decoder *d, uint8_t *buf, uint32_t fmax,
                                  uint8_t byte, uint32_t *result);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_FRAME_COBS_H_ */
