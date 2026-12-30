// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/services_cross/src/pb.c The protobuf codec of pb.h.
 * @ingroup link_tests */
#include "pb.h"

#include <string.h>
#include <tpp/link.h>

#define WIRE_VARINT 0u
#define WIRE_FIXED64 1u
#define WIRE_LENGTH 2u
#define WIRE_FIXED32 5u
#define VARINT_MAX_BYTES 10u

/** Appends a varint at *at; 0 when it does not fit in cap. */
static int put_varint(uint8_t *out, uint32_t cap, uint32_t *at, uint64_t v) {
    do {
        uint8_t byte = (uint8_t)(v & 0x7fu);
        v >>= 7;
        if (*at >= cap) {
            return 0;
        }
        out[(*at)++] = (uint8_t)(byte | (v != 0u ? 0x80u : 0u));
    } while (v != 0u);
    return 1;
}

/** Reads a varint at *at; 0 when it is cut short or longer than VARINT_MAX_BYTES. */
static int get_varint(const uint8_t *in, uint32_t len, uint32_t *at, uint64_t *v) {
    uint64_t result = 0u;
    for (uint32_t i = 0u; i < VARINT_MAX_BYTES && *at < len; i++) {
        uint8_t byte = in[(*at)++];
        result |= (uint64_t)(byte & 0x7fu) << (7u * i);
        if ((byte & 0x80u) == 0u) {
            *v = result;
            return 1;
        }
    }
    return 0;
}

/** The value of a scalar field at p as the varint it is sent as (an int32 is
 * sign-extended). */
static uint64_t scalar_of(const pb_field *f, const uint8_t *p) {
    int32_t x32;
    int64_t x64;
    if (f->kind == PB_INT64) {
        memcpy(&x64, p, sizeof x64);
        return (uint64_t)x64;
    }
    memcpy(&x32, p, sizeof x32);
    if (f->kind == PB_SINT32) {
        return (uint32_t)(((uint32_t)x32 << 1) ^ (uint32_t)(x32 >> 31));
    }
    return (uint64_t)(int64_t)x32;
}

/** Stores a varint v into the scalar field at p, in the width of the field. */
static void store_scalar(const pb_field *f, uint8_t *p, uint64_t v) {
    int32_t x32;
    int64_t x64;
    if (f->kind == PB_INT64) {
        x64 = (int64_t)v;
        memcpy(p, &x64, sizeof x64);
        return;
    }
    if (f->kind == PB_SINT32) {
        x32 = (int32_t)(v >> 1) ^ -(int32_t)(v & 1u);
    } else {
        x32 = (int32_t)(uint32_t)v;
    }
    memcpy(p, &x32, sizeof x32);
}

/// Encodes msg by the table m into out; TPP_LINK_OK, or an error when cap is too small or
/// a nested message too long.
/* As deep as the tables of messages nest. */
/* NOLINTBEGIN(misc-no-recursion) */
int32_t pb_encode(const pb_msg *m, const void *msg, uint8_t *out, uint32_t cap,
                  uint32_t *len) {
    /* NOLINTEND(misc-no-recursion) */
    uint32_t at = 0u;
    for (uint32_t i = 0u; i < m->count; i++) {
        const pb_field *f = &m->fields[i];
        const uint8_t *p = (const uint8_t *)msg + f->offset;
        if (f->kind == PB_MESSAGE) {
            uint8_t body[PB_NESTED_MAX];
            uint32_t n = 0u;
            if (pb_encode(f->sub, p, body, sizeof body, &n) != TPP_LINK_OK) {
                return TPP_LINK_E_BUFFER_TOO_SMALL;
            }
            if (!put_varint(out, cap, &at, (uint64_t)f->number << 3 | WIRE_LENGTH) ||
                !put_varint(out, cap, &at, n)) {
                return TPP_LINK_E_BUFFER_TOO_SMALL;
            }
            if (n > cap - at) {
                return TPP_LINK_E_BUFFER_TOO_SMALL;
            }
            memcpy(out + at, body, n);
            at += n;
        } else {
            uint64_t v = scalar_of(f, p);
            if (v == 0u) {
                continue;
            }
            if (!put_varint(out, cap, &at, (uint64_t)f->number << 3 | WIRE_VARINT) ||
                !put_varint(out, cap, &at, v)) {
                return TPP_LINK_E_BUFFER_TOO_SMALL;
            }
        }
    }
    *len = at;
    return TPP_LINK_OK;
}

/** The field of m with this number and wire shape, or null for one the message does not
 * have. */
static const pb_field *find(const pb_msg *m, uint64_t number, int is_message) {
    for (uint32_t i = 0u; i < m->count; i++) {
        if (m->fields[i].number == number &&
            (m->fields[i].kind == PB_MESSAGE) == (is_message != 0)) {
            return &m->fields[i];
        }
    }
    return NULL;
}

/// Decodes len bytes into msg by the table m, skipping unknown fields; TPP_LINK_OK, or
/// TPP_LINK_E_INVALID_ARGUMENT for bytes that are not a message.
/* As deep as the tables of messages nest. */
/* NOLINTBEGIN(misc-no-recursion) */
int32_t pb_decode(const pb_msg *m, const uint8_t *in, uint32_t len, void *msg) {
    /* NOLINTEND(misc-no-recursion) */
    uint32_t at = 0u;
    while (at < len) {
        uint64_t key, v = 0u;
        const pb_field *f;
        uint32_t wire;
        if (!get_varint(in, len, &at, &key)) {
            return TPP_LINK_E_INVALID_ARGUMENT;
        }
        wire = (uint32_t)(key & 7u);
        if (wire == WIRE_FIXED64 || wire == WIRE_FIXED32) {
            uint32_t skip = wire == WIRE_FIXED64 ? 8u : 4u;
            if (skip > len - at) {
                return TPP_LINK_E_INVALID_ARGUMENT;
            }
            at += skip;
            continue;
        }
        if ((wire != WIRE_VARINT && wire != WIRE_LENGTH) ||
            !get_varint(in, len, &at, &v)) {
            return TPP_LINK_E_INVALID_ARGUMENT;
        }
        f = find(m, key >> 3, wire == WIRE_LENGTH);
        if (wire == WIRE_LENGTH) {
            if (v > len - at) {
                return TPP_LINK_E_INVALID_ARGUMENT;
            }
            if (f != NULL && pb_decode(f->sub, in + at, (uint32_t)v,
                                       (uint8_t *)msg + f->offset) != TPP_LINK_OK) {
                return TPP_LINK_E_INVALID_ARGUMENT;
            }
            at += (uint32_t)v;
        } else if (f != NULL) {
            store_scalar(f, (uint8_t *)msg + f->offset, v);
        }
    }
    return TPP_LINK_OK;
}
