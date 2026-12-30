// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/shared/handover.c The hand-over queue; see handover.h. A bounded
 * ring of slots, each with a sequence word: the sequence says whose turn the slot is.
 * @ingroup link_shared */
#include "link/drivers/shared/handover.h"

#include <stddef.h>
#include <string.h>

#include "link/drivers/shared/word.h"
#include "tpp/link.h"

/** The operations on the shared 32-bit words are those of word.h: the compiler's C11
   atomic builtins where the CPU has lock-free 32-bit atomics, and a critical section that
   the platform supplies (critical.h) where it has not. The algorithm below is the same
   for both; the lock is held only for one word, never while a record is copied.
   <stdatomic.h> is not used because the include path of the arm-none-eabi toolchain of
   this repository reaches libstdc++'s stdatomic.h first, which is empty in C. This one is
   the load with acquire. */
#define LOAD_ACQUIRE(p) tpp_link_word_load(p)
#define STORE_RELEASE(p, v) \
    tpp_link_word_store((p), (v))  ///< The store with release, of word.h.
#define CLAIM(p, expected, v) \
    tpp_link_word_claim((p), (expected), (v))  ///< The compare-and-swap, of word.h.

#define MAX_SLOTS 1024u   /**< the most slots of one queue */
#define MAX_RECORD 65535u /**< the largest record, in bytes */
#define SLOT_HEAD 8u      /**< the sequence word and the length */

/** The state, in the bytes of the caller's union. mem is NULL for a queue that was never
 * made. */
typedef struct state {
    uint8_t *mem;    /**< the caller's memory of the slots */
    uint32_t tail;   /**< shared word: next position to claim: every producer */
    uint32_t head;   /**< next position to read: the consumer only */
    uint32_t mask;   /**< the slots less one: a position and the mask give the slot */
    uint32_t stride; /**< the bytes of one slot, head included */
    uint32_t record; /**< the largest record, in bytes */
} state;

_Static_assert(sizeof(state) <= sizeof(tpp_link_handover),
               "the queue state fits the caller's union");
_Static_assert(_Alignof(state) <= _Alignof(tpp_link_handover),
               "the union aligns the queue state");

/** The slot of position pos: a sequence word, the length, then the record. @param s the
 * queue's state @param pos the position @return the slot's sequence word */
static uint32_t *seq_of(const state *s, uint32_t pos) {
    return (uint32_t *)(void *)(s->mem + (size_t)(pos & s->mask) * s->stride);
}

/** The length word of a slot, right after its sequence word. @param seq the slot's
 * sequence word @return its length word */
static uint32_t *len_of(uint32_t *seq) {
    return (uint32_t *)(void *)((uint8_t *)(void *)seq + sizeof(uint32_t));
}

/** The data of a slot, after its head. @param seq the slot's sequence word @return its
 * data */
static uint8_t *data_of(uint32_t *seq) {
    return (uint8_t *)(void *)seq + SLOT_HEAD;
}

uint32_t tpp_link_handover_memory_size(uint32_t slots, uint32_t record_bytes) {
    if (slots < 2u || slots > MAX_SLOTS || (slots & (slots - 1u)) != 0u ||
        record_bytes == 0u || record_bytes > MAX_RECORD) {
        return 0u;
    }
    return slots * (SLOT_HEAD + ((record_bytes + 7u) & ~7u));
}

int32_t tpp_link_handover_init(tpp_link_handover *q, void *memory, uint32_t memory_len,
                               uint32_t slots, uint32_t record_bytes) {
    const uint32_t need = tpp_link_handover_memory_size(slots, record_bytes);
    if (q == NULL || memory == NULL || need == 0u || ((uintptr_t)memory & 7u) != 0u) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (memory_len < need) {
        return TPP_LINK_E_BUFFER_TOO_SMALL;
    }
    state *s = (state *)(void *)q->bytes;
    s->mem = (uint8_t *)memory;
    s->head = 0u;
    s->mask = slots - 1u;
    s->stride =
        SLOT_HEAD + ((record_bytes + 7u) &
                     ~7u); /* what memory_size gave each slot: no division, so a CPU
                              without a divide instruction needs no libgcc routine */
    s->record = record_bytes;
    s->tail = 0u;
    for (uint32_t i = 0u; i < slots; i++) {
        *seq_of(s, i) = i; /* slot i is free for the producer that claims position i */
    }
    tpp_link_word_publish();
    return TPP_LINK_OK;
}

/** Claims the next slot and copies head and then body into it; see
 * tpp_link_handover_put2. @param s the queue's state @param head the first part
 * @param head_len its bytes @param body the second part @param body_len its bytes @return
 * as tpp_link_handover_put2 */
static int32_t put_parts(state *s, const void *head, uint32_t head_len, const void *body,
                         uint32_t body_len) {
    uint32_t pos = tpp_link_word_peek(&s->tail);
    for (;;) {
        uint32_t *seq = seq_of(s, pos);
        const int32_t diff = (int32_t)(LOAD_ACQUIRE(seq) - pos);
        if (diff == 0) { /* the slot is free for this position: claim it */
            if (CLAIM(&s->tail, &pos, pos + 1u)) {
                *len_of(seq) = head_len + body_len;
                memcpy(data_of(seq), head, head_len);
                if (body_len != 0u) {
                    memcpy(data_of(seq) + head_len, body, body_len);
                }
                STORE_RELEASE(seq, pos + 1u); /* publish */
                return TPP_LINK_OK;
            }
        } else if (diff < 0) { /* the consumer has not freed this slot since the last lap:
                                  full */
            return TPP_LINK_E_WOULD_BLOCK;
        } else { /* another producer claimed the position: look at the new tail */
            pos = tpp_link_word_peek(&s->tail);
        }
    }
}

int32_t tpp_link_handover_put2(tpp_link_handover *q, const void *head, uint32_t head_len,
                               const void *body, uint32_t body_len) {
    if (q == NULL || head == NULL || (body == NULL && body_len != 0u)) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    state *s = (state *)(void *)q->bytes;
    if (s->mem == NULL) {
        return TPP_LINK_E_BAD_STATE;
    }
    if (head_len == 0u || head_len > s->record || body_len > s->record - head_len) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    return put_parts(s, head, head_len, body, body_len);
}

int32_t tpp_link_handover_put(tpp_link_handover *q, const void *record, uint32_t len) {
    return tpp_link_handover_put2(q, record, len, NULL, 0u);
}

int32_t tpp_link_handover_get(tpp_link_handover *q, void *record, uint32_t cap,
                              uint32_t *len) {
    if (q == NULL || len == NULL || (record == NULL && cap != 0u)) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    state *s = (state *)(void *)q->bytes;
    if (s->mem == NULL) {
        return TPP_LINK_E_BAD_STATE;
    }
    *len = 0u;
    uint32_t *seq = seq_of(s, s->head);
    if (LOAD_ACQUIRE(seq) != s->head + 1u) {
        return TPP_LINK_OK; /* empty, or claimed and not yet published */
    }
    const uint32_t n = *len_of(seq);
    if (n > cap) {
        *len = n;
        return TPP_LINK_E_BUFFER_TOO_SMALL;
    }
    if (n > 0u) {
        memcpy(record, data_of(seq), n); /* record may be NULL when there is no byte */
    }
    *len = n;
    STORE_RELEASE(seq,
                  s->head + s->mask + 1u); /* free for the producer of the next lap */
    s->head++;
    return TPP_LINK_OK;
}
