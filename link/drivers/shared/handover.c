/* The hand-over queue; see handover.h. A bounded ring of slots, each with a sequence word: the sequence says whose turn the slot is. */
#include "link/drivers/shared/handover.h"

#include <stddef.h>
#include <string.h>

#include "tpp/link.h"

/* The C11 atomic operations on plain 32-bit words, as the compiler's builtins (GCC and clang: the C11 memory model, no header). <stdatomic.h> is not
   used because the include path of the arm-none-eabi toolchain of this repository reaches libstdc++'s stdatomic.h first, which is empty in C. */
_Static_assert(__GCC_ATOMIC_INT_LOCK_FREE == 2 && sizeof(uint32_t) == sizeof(int), "the hand-over queue needs lock-free 32-bit atomics");
#define LOAD_ACQUIRE(p) __atomic_load_n((p), __ATOMIC_ACQUIRE)
#define STORE_RELEASE(p, v) __atomic_store_n((p), (v), __ATOMIC_RELEASE)
#define CLAIM(p, expected, v) __atomic_compare_exchange_n((p), (expected), (v), 1, __ATOMIC_RELAXED, __ATOMIC_RELAXED)

#define MAX_SLOTS 1024u
#define MAX_RECORD 65535u
#define SLOT_HEAD 8u /* the sequence word and the length */

/* The state, in the bytes of the caller's union. mem is NULL for a queue that was never made. */
typedef struct state {
    uint8_t *mem;
    uint32_t tail;    /* atomic: next position to claim: every producer */
    uint32_t head;    /* next position to read: the consumer only */
    uint32_t mask, stride, record;
} state;

_Static_assert(sizeof(state) <= sizeof(tpp_link_handover), "the queue state fits the caller's union");
_Static_assert(_Alignof(state) <= _Alignof(tpp_link_handover), "the union aligns the queue state");

/* The slot of position pos: a sequence word, the length, then the record. */
static uint32_t *seq_of(const state *s, uint32_t pos) {
    return (uint32_t *)(void *)(s->mem + (size_t)(pos & s->mask) * s->stride);
}

static uint32_t *len_of(uint32_t *seq) {
    return (uint32_t *)(void *)((uint8_t *)(void *)seq + sizeof(uint32_t));
}

static uint8_t *data_of(uint32_t *seq) {
    return (uint8_t *)(void *)seq + SLOT_HEAD;
}

uint32_t tpp_link_handover_memory_size(uint32_t slots, uint32_t record_bytes) {
    if (slots < 2u || slots > MAX_SLOTS || (slots & (slots - 1u)) != 0u || record_bytes == 0u || record_bytes > MAX_RECORD) {
        return 0u;
    }
    return slots * (SLOT_HEAD + ((record_bytes + 7u) & ~7u));
}

int32_t tpp_link_handover_init(tpp_link_handover *q, void *memory, uint32_t memory_len, uint32_t slots, uint32_t record_bytes) {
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
    s->stride = need / slots;
    s->record = record_bytes;
    s->tail = 0u;
    for (uint32_t i = 0u; i < slots; i++) {
        *seq_of(s, i) = i; /* slot i is free for the producer that claims position i */
    }
    __atomic_thread_fence(__ATOMIC_RELEASE);
    return TPP_LINK_OK;
}

/* Claims the next slot and copies head and then body into it; see tpp_link_handover_put2. */
static int32_t put_parts(state *s, const void *head, uint32_t head_len, const void *body, uint32_t body_len) {
    uint32_t pos = __atomic_load_n(&s->tail, __ATOMIC_RELAXED);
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
        } else if (diff < 0) { /* the consumer has not freed this slot since the last lap: full */
            return TPP_LINK_E_WOULD_BLOCK;
        } else { /* another producer claimed the position: look at the new tail */
            pos = __atomic_load_n(&s->tail, __ATOMIC_RELAXED);
        }
    }
}

int32_t tpp_link_handover_put2(tpp_link_handover *q, const void *head, uint32_t head_len, const void *body, uint32_t body_len) {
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

int32_t tpp_link_handover_get(tpp_link_handover *q, void *record, uint32_t cap, uint32_t *len) {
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
    memcpy(record, data_of(seq), n);
    *len = n;
    STORE_RELEASE(seq, s->head + s->mask + 1u); /* free for the producer of the next lap */
    s->head++;
    return TPP_LINK_OK;
}
