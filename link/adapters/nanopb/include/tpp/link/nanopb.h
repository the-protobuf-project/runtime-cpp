// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/adapters/nanopb/include/tpp/link/nanopb.h
 * The tpp_link_codec of a message that nanopb's generator wrote: encode and decode over
 * pb_encode and pb_decode, for C (and for the C++ header nanopb.hpp, which uses the two
 * functions below). Optional, and outside the core: nothing of the core, of link_typed.h
 * or of the generated code includes it. nanopb is not part of this repository (zlib
 * licence, https://github.com/nanopb/nanopb); README.md of this folder says how a build
 * is given its folder.
 *
 * One line in the .c file that builds the codecs struct, for each message, and one
 * initialiser: TPP_LINK_NANOPB_DEFINE(acme_thermo_v1_Reading,
 * THERMO_LINK_READING_MAX_SIZE);   // THERMO_LINK_READING_MAX_SIZE: the generated bound
 *   ... .reading = TPP_LINK_NANOPB_CODEC(acme_thermo_v1_Reading,
 * THERMO_LINK_READING_MAX_SIZE)
 *
 * The size rule. MAX_SIZE is the generated bound of docs/generator.md section 8, computed
 * from the buf.validate bounds. The struct of nanopb is made from the .options file, with
 * every number at its full width, so TYPE_size is equal to the bound or larger, never
 * smaller for a correct .options file. So:
 *  - the buffer that the encoder writes into is at most MAX_SIZE bytes: a message that is
 * outside the bounds of the proto (a number or a count above its bound) is
 * BUFFER_TOO_SMALL and never writes past MAX_SIZE, whatever the caller's buffer holds;
 *  - the compile-time check is TYPE_size >= MAX_SIZE: a struct that cannot hold every
 * message the proto allows (an .options file that is too small) does not compile. Equal
 * or larger passes; the check is about the struct, not the other way round. A message
 * with a callback field has no TYPE_size, so it does not compile either: no callbacks, no
 * heap (PB_ENABLE_MALLOC is not used).
 * @ingroup link_nanopb */
#ifndef TPP_LINK_NANOPB_H
#define TPP_LINK_NANOPB_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include <pb_decode.h>
#include <pb_encode.h>

#include "tpp/link_typed.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Encodes msg (a struct of fields) into out, at most min(cap, max_size) bytes, and sets
 * *len to the bytes written (0 on failure). TPP_LINK_OK; TPP_LINK_E_BUFFER_TOO_SMALL when
 * the encoding does not fit in min(cap, max_size) bytes (nothing is written past them);
 * TPP_LINK_E_INVALID_ARGUMENT for a NULL, or a message that nanopb cannot encode (a
 * string without its NUL, a count above its array).
 * @param fields the nanopb descriptor of the message @param msg the message @param out
 * receives the bytes, or NULL when cap is 0 @param cap its bytes
 * @param max_size the largest encoding of the message @param len receives the bytes
 * written @return TPP_LINK_OK, or an error code as above
 */
static inline int32_t tpp_link_nanopb_encode(const pb_msgdesc_t *fields, const void *msg,
                                             uint8_t *out, uint32_t cap,
                                             uint32_t max_size, uint32_t *len) {
    size_t need = 0;
    uint8_t none[1] = {0};
    pb_ostream_t s;
    if (len == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    *len = 0;
    cap = cap < max_size ? cap : max_size;
    if (fields == NULL || msg == NULL || (out == NULL && cap != 0)) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    s = pb_ostream_from_buffer(out == NULL ? none : out, cap);
    if (pb_encode(&s, fields, msg)) {
        *len = (uint32_t)s.bytes_written;
        return TPP_LINK_OK;
    }
    /* Whether the stream was full is not told by a flag (and PB_NO_ERRMSG has no text):
     * ask for the size, which fails for a bad message only. */
    return pb_get_encoded_size(&need, fields, msg) && need > cap
               ? TPP_LINK_E_BUFFER_TOO_SMALL
               : TPP_LINK_E_INVALID_ARGUMENT;
}

/**
 * Decodes len bytes into msg, a struct of size bytes: nanopb sets every field to its
 * default first (proto3: zero), so the caller need not zero it. TPP_LINK_OK, or
 * TPP_LINK_E_INVALID_ARGUMENT for a NULL or for bytes that are not a message (a cut
 * varint, a length past the end, a string or bytes that is longer than its array, more
 * items than its count): msg is then all zero, and nothing is written past size bytes. in
 * may be NULL when len is 0.
 * @param fields the nanopb descriptor of the message @param size the bytes of the struct
 * @param in the bytes @param len their count @param msg receives the message
 * @return TPP_LINK_OK, or TPP_LINK_E_INVALID_ARGUMENT
 */
static inline int32_t tpp_link_nanopb_decode(const pb_msgdesc_t *fields, size_t size,
                                             const uint8_t *in, uint32_t len, void *msg) {
    pb_istream_t s;
    if (fields == NULL || msg == NULL || (in == NULL && len != 0)) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    s = pb_istream_from_buffer(in, len);
    if (pb_decode(&s, fields, msg)) {
        return TPP_LINK_OK;
    }
    memset(msg, 0, size);
    return TPP_LINK_E_INVALID_ARGUMENT;
}

#ifdef __cplusplus
} /* extern "C" */
#endif

/**
 * Defines the two functions TYPE_link_encode and TYPE_link_decode of the nanopb message
 * TYPE (static, so one .c file that builds the codecs struct), and asserts at compile
 * time that TYPE_size >= MAX_SIZE (a message with a callback field has no TYPE_size, so
 * it fails to compile). MAX_SIZE is the generated bound, for example
 * THERMO_LINK_READING_MAX_SIZE. Write a semicolon after it.
 */
#define TPP_LINK_NANOPB_DEFINE(TYPE, MAX_SIZE)                                        \
    /** The encoder of TYPE: at most MAX_SIZE bytes. */                               \
    static int32_t TYPE##_link_encode(const void *msg, uint8_t *out, uint32_t cap,    \
                                      uint32_t *len) {                                \
        return tpp_link_nanopb_encode(TYPE##_fields, msg, out, cap, (MAX_SIZE), len); \
    }                                                                                 \
    static int32_t TYPE##_link_decode(const uint8_t *in, uint32_t len, void *msg) {   \
        return tpp_link_nanopb_decode(TYPE##_fields, sizeof(TYPE), in, len, msg);     \
    }                                                                                 \
    TPP_LINK_NANOPB_CHECK(TYPE, MAX_SIZE)

/**
 * The compile-time checks alone, for a codec that is not made by TPP_LINK_NANOPB_DEFINE
 * (the C++ one): TYPE_size >= MAX_SIZE, which fails for an .options file with a max_size
 * or max_count too small for the bound, or none (callbacks). Write a semicolon after it.
 */
#define TPP_LINK_NANOPB_CHECK(TYPE, MAX_SIZE)                                    \
    TPP_LINK_STATIC_ASSERT((TYPE##_size) >= (MAX_SIZE),                          \
                           #TYPE "_size is below the generated bound " #MAX_SIZE \
                                 ": raise max_size or max_count in the .options file")

/**
 * The initialiser of a tpp_link_codec for the message TYPE that TPP_LINK_NANOPB_DEFINE
 * made: .encode, .decode, .max_size = MAX_SIZE, in this order. The generated
 * NAME_CODEC(enc, dec) macros of the service take the two functions and set the same
 * max_size.
 */
#define TPP_LINK_NANOPB_CODEC(TYPE, MAX_SIZE) \
    {.encode = TYPE##_link_encode, .decode = TYPE##_link_decode, .max_size = (MAX_SIZE)}

#endif /* TPP_LINK_NANOPB_H */
