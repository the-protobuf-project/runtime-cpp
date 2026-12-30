// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/services_cross/src/pb.h A small protobuf codec for the messages of
 * the cross test, by hand: a message is a table of fields (number, kind, offset in the C
 * struct). @ingroup link_tests */
#ifndef SERVICES_CROSS_PB_H
#define SERVICES_CROSS_PB_H
#include <stdint.h>

/** The kinds of field the example has: int32, int64, sint32 (zigzag) and a nested
 * message. */
enum {
    PB_INT32 = 1,
    PB_INT64,
    PB_SINT32,
    PB_MESSAGE
};

/** The description of a message (declared here because a field of kind PB_MESSAGE points
 * to one). */
struct pb_msg;

/** One field: its number, its kind, its byte offset in the C struct and, for PB_MESSAGE,
 * the description of the nested message. */
typedef struct pb_field {
    uint8_t number, kind;
    uint16_t offset;
    const struct pb_msg *sub;
} pb_field;

/** The description of a message: its fields, in the order of the proto. */
typedef struct pb_msg {
    uint32_t count;
    const pb_field *fields;
} pb_msg;

/** The longest nested message pb_encode writes: 127 bytes, so that its length is one
 * byte. */
#define PB_NESTED_MAX 127u

/**
 * Encodes msg as proto3 does: a scalar that is 0 is left out, a nested message is always
 * written. TPP_LINK_OK with *len set; TPP_LINK_E_BUFFER_TOO_SMALL when cap bytes do not
 * hold it (or a nested message is longer than PB_NESTED_MAX).
 */
int32_t pb_encode(const pb_msg *m, const void *msg, uint8_t *out, uint32_t cap,
                  uint32_t *len);

/** Decodes len bytes into msg, which the caller zeroed: unknown fields are skipped.
 * TPP_LINK_OK, or TPP_LINK_E_INVALID_ARGUMENT for bytes that are not a message. */
int32_t pb_decode(const pb_msg *m, const uint8_t *in, uint32_t len, void *msg);
#endif
