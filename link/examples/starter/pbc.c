/* The protobuf codec of pbc.h. */
#include "pbc.h"

#include <string.h>
#include <tpp/link.h>

#define WIRE_VARINT 0u
#define WIRE_FIXED64 1u
#define WIRE_LENGTH 2u
#define WIRE_FIXED32 5u
#define VARINT_MAX_BYTES 10u

/* Writes v as a varint at out[*at]; 0 when cap is too small. */
static int put_varint(uint8_t *out, uint32_t cap, uint32_t *at, uint64_t v) {
    do {
        uint8_t byte = (uint8_t)(v & 0x7fu);
        v >>= 7;
        if (*at >= cap) return 0;
        out[(*at)++] = (uint8_t)(byte | (v != 0u ? 0x80u : 0u));
    } while (v != 0u);
    return 1;
}

/* Reads a varint of at most ten bytes from in[*at]; 0 when it is cut off or too long. */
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

/* The varint value of a scalar field of a struct: sign-extended for int32, zigzag for sint32. */
static uint64_t scalar_of(const pbc_field *f, const uint8_t *p) {
    int32_t x32;
    int64_t x64;
    if (f->kind == PBC_INT64) {
        memcpy(&x64, p, sizeof x64);
        return (uint64_t)x64;
    }
    memcpy(&x32, p, sizeof x32);
    if (f->kind == PBC_SINT32) return ((uint32_t)x32 << 1) ^ (uint32_t)(x32 >> 31);
    return (uint64_t)(int64_t)x32;
}

/* Stores a decoded varint value into the scalar field of a struct. */
static void store_scalar(const pbc_field *f, uint8_t *p, uint64_t v) {
    int32_t x32;
    int64_t x64;
    if (f->kind == PBC_INT64) {
        x64 = (int64_t)v;
        memcpy(p, &x64, sizeof x64);
        return;
    }
    if (f->kind == PBC_SINT32) {
        uint32_t u = (uint32_t)v;
        x32 = (int32_t)((u >> 1) ^ (0u - (u & 1u)));
    } else {
        x32 = (int32_t)(uint32_t)v;
    }
    memcpy(p, &x32, sizeof x32);
}

int32_t pbc_encode(const pbc_msg *m, const void *msg, uint8_t *out, uint32_t cap, uint32_t *len) {
    uint32_t at = 0u;
    for (uint32_t i = 0u; i < m->count; i++) {
        const pbc_field *f = &m->fields[i];
        const uint8_t *p = (const uint8_t *)msg + f->offset;
        if (f->kind == PBC_MESSAGE) {
            uint8_t body[PBC_NESTED_MAX];
            uint32_t n = 0u;
            if (pbc_encode(f->sub, p, body, sizeof body, &n) != TPP_LINK_OK) return TPP_LINK_E_BUFFER_TOO_SMALL;
            if (!put_varint(out, cap, &at, (uint64_t)f->number << 3 | WIRE_LENGTH) || !put_varint(out, cap, &at, n)) return TPP_LINK_E_BUFFER_TOO_SMALL;
            if (n > cap - at) return TPP_LINK_E_BUFFER_TOO_SMALL;
            memcpy(out + at, body, n);
            at += n;
        } else {
            uint64_t v = scalar_of(f, p);
            if (v == 0u) continue;
            if (!put_varint(out, cap, &at, (uint64_t)f->number << 3 | WIRE_VARINT) || !put_varint(out, cap, &at, v)) return TPP_LINK_E_BUFFER_TOO_SMALL;
        }
    }
    *len = at;
    return TPP_LINK_OK;
}

/* The field of the table with this number, a message or a scalar by is_message; NULL when there is none. */
static const pbc_field *find(const pbc_msg *m, uint64_t number, int is_message) {
    for (uint32_t i = 0u; i < m->count; i++) {
        if (m->fields[i].number == number && (m->fields[i].kind == PBC_MESSAGE) == (is_message != 0)) return &m->fields[i];
    }
    return NULL;
}

int32_t pbc_decode(const pbc_msg *m, const uint8_t *in, uint32_t len, void *msg) {
    uint32_t at = 0u;
    while (at < len) {
        uint64_t key, v = 0u;
        const pbc_field *f;
        uint32_t wire;
        if (!get_varint(in, len, &at, &key)) return TPP_LINK_E_INVALID_ARGUMENT;
        wire = (uint32_t)(key & 7u);
        if (wire == WIRE_FIXED64 || wire == WIRE_FIXED32) {   /* no field of the example has them: skipped */
            uint32_t skip = wire == WIRE_FIXED64 ? 8u : 4u;
            if (skip > len - at) return TPP_LINK_E_INVALID_ARGUMENT;
            at += skip;
            continue;
        }
        if ((wire != WIRE_VARINT && wire != WIRE_LENGTH) || !get_varint(in, len, &at, &v)) return TPP_LINK_E_INVALID_ARGUMENT;
        f = find(m, key >> 3, wire == WIRE_LENGTH);
        if (wire == WIRE_LENGTH) {
            if (v > len - at) return TPP_LINK_E_INVALID_ARGUMENT;
            if (f != NULL && pbc_decode(f->sub, in + at, (uint32_t)v, (uint8_t *)msg + f->offset) != TPP_LINK_OK) return TPP_LINK_E_INVALID_ARGUMENT;
            at += (uint32_t)v;
        } else if (f != NULL) {
            store_scalar(f, (uint8_t *)msg + f->offset, v);
        }
    }
    return TPP_LINK_OK;
}
