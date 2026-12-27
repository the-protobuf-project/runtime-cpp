/* A small protobuf codec by hand (no nanopb): a message is a table of fields (number, kind, offset in the C struct). It writes and reads the wire format
   of proto3 for the scalar kinds and the nested messages this example needs, and it needs no memory but the stack: a nested message is at most PBC_NESTED_MAX bytes. */
#ifndef STARTER_PBC_H
#define STARTER_PBC_H
#include <stdint.h>

/** The kinds of field: int32, int64, sint32 (zigzag) and a nested message. Add a kind here and in pbc.c when your own proto needs one (bool, uint32, ...). */
enum { PBC_INT32 = 1, PBC_INT64, PBC_SINT32, PBC_MESSAGE };

/** The description of a message (declared first because a field of kind PBC_MESSAGE points to one). */
struct pbc_msg;

/** One field: its number, its kind, its byte offset in the C struct and, for PBC_MESSAGE, the description of the nested message (else NULL). */
typedef struct pbc_field {
    uint8_t number, kind;
    uint16_t offset;
    const struct pbc_msg *sub;
} pbc_field;

/** The description of a message: how many fields it has and the fields, in the order of the proto. */
typedef struct pbc_msg {
    uint32_t count;
    const pbc_field *fields;
} pbc_msg;

/** The longest nested message pbc_encode writes: 127 bytes, so that its length takes one byte and the scratch space on the stack is bounded. */
#define PBC_NESTED_MAX 127u

/**
 * Encodes the struct msg as proto3 does: a scalar that is 0 is left out, a nested message is always written. TPP_LINK_OK with *len set;
 * TPP_LINK_E_BUFFER_TOO_SMALL when cap bytes do not hold it, or a nested message is longer than PBC_NESTED_MAX.
 */
int32_t pbc_encode(const pbc_msg *m, const void *msg, uint8_t *out, uint32_t cap, uint32_t *len);

/**
 * Decodes len bytes into the struct msg, which the caller zeroed. Fields that are not in the table are skipped, a field of another wire type than the table's is skipped too.
 * TPP_LINK_OK, or TPP_LINK_E_INVALID_ARGUMENT for bytes that are not a message (a cut varint, a length past the end, a group).
 */
int32_t pbc_decode(const pbc_msg *m, const uint8_t *in, uint32_t len, void *msg);
#endif
