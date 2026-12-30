// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/include/tpp/link/trace_ring.h
 * A fixed ring of trace events (docs/tracing-hooks.md section 1): the one consumer that
 * the C core ships, for a device that sends its events out later (to a phone, over a
 * topic). The storage is the caller's, the ring never allocates and has no lock, and the
 * hook of a link is tpp_link_trace_ring_put with the ring as trace_user. The ring is for
 * one thread: the hook that puts and the code that takes run in the thread that owns the
 * link, one after the other (a call of take from inside an entry point is a call from the
 * hook's own thread and is fine; a take from another thread is not). The ring never
 * waits: when it is full it drops, and it counts what it dropped. Include after
 * "tpp/link.h". Every function is static inline; nothing is linked.
 * @ingroup link_abi */
#ifndef TPP_LINK_LINK_TRACE_RING_H_
#define TPP_LINK_LINK_TRACE_RING_H_

#include <stddef.h>
#include <stdint.h>

#include "tpp/link.h"

#ifdef __cplusplus
extern "C" {
#endif

/** What a full ring does with a new event. */
enum {
    /// the new event is dropped: the ring keeps the first events it got
    TPP_LINK_TRACE_RING_DROP_NEWEST = 0,
    TPP_LINK_TRACE_RING_DROP_OLDEST = 1 /**< the oldest event is dropped and the new one
                                           is kept: the ring keeps the newest events */
};

/** The state of a ring. Fill it only with tpp_link_trace_ring_init. */
typedef struct tpp_link_trace_ring {
    tpp_link_trace *slots; /**< the caller's storage */
    uint32_t capacity;     /**< the number of events the storage holds */
    uint32_t policy;       /**< TPP_LINK_TRACE_RING_* */
    uint32_t head;         /**< the index of the oldest event */
    uint32_t count;        /**< the events held now */
    uint32_t dropped;      /**< the events dropped since init, saturating at 0xFFFFFFFF */
} tpp_link_trace_ring;

/** Prepares ring over storage of capacity events with the policy (TPP_LINK_TRACE_RING_*).
 * INVALID_ARGUMENT for a null pointer, no capacity or an unknown policy; else OK.
 * @param ring the ring @param storage the caller's storage @param capacity the events it
 * holds
 * @param policy TPP_LINK_TRACE_RING_* @return TPP_LINK_OK, or INVALID_ARGUMENT */
static inline int32_t tpp_link_trace_ring_init(tpp_link_trace_ring *ring,
                                               tpp_link_trace *storage, uint32_t capacity,
                                               uint32_t policy) {
    if (ring == NULL || storage == NULL || capacity == 0u ||
        policy > (uint32_t)TPP_LINK_TRACE_RING_DROP_OLDEST) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    ring->slots = storage;
    ring->capacity = capacity;
    ring->policy = policy;
    ring->head = 0u;
    ring->count = 0u;
    ring->dropped = 0u;
    return TPP_LINK_OK;
}

/** The hook for tpp_link_config.on_trace: user is the tpp_link_trace_ring. It copies the
 * event, or drops one and counts it when the ring is full; it never blocks. @param user
 * the ring @param e the event */
static inline void tpp_link_trace_ring_put(void *user, const tpp_link_trace *e) {
    tpp_link_trace_ring *r = (tpp_link_trace_ring *)user;
    if (r == NULL || e == NULL || r->capacity == 0u) {
        return;
    }
    if (r->count == r->capacity) {
        if (r->dropped != 0xFFFFFFFFu) {
            r->dropped += 1u;
        }
        if (r->policy != (uint32_t)TPP_LINK_TRACE_RING_DROP_OLDEST) {
            return;
        }
        r->head =
            (r->head + 1u) % r->capacity; /* the oldest event is overwritten below */
        r->count -= 1u;
    }
    r->slots[(r->head + r->count) % r->capacity] = *e;
    r->count += 1u;
}

/** Copies the oldest event to *out and removes it. NOT_FOUND when the ring is empty;
 * INVALID_ARGUMENT for a null pointer; else OK. @param ring the ring @param out receives
 * the event @return TPP_LINK_OK, NOT_FOUND or INVALID_ARGUMENT */
static inline int32_t tpp_link_trace_ring_take(tpp_link_trace_ring *ring,
                                               tpp_link_trace *out) {
    if (ring == NULL || out == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (ring->count == 0u) {
        return TPP_LINK_E_NOT_FOUND;
    }
    *out = ring->slots[ring->head];
    ring->head = (ring->head + 1u) % ring->capacity;
    ring->count -= 1u;
    return TPP_LINK_OK;
}

/** The events held now. @param ring the ring @return the events, 0 for NULL */
static inline uint32_t tpp_link_trace_ring_size(const tpp_link_trace_ring *ring) {
    return ring != NULL ? ring->count : 0u;
}

/** The events dropped since init: with the gap in the numbers (tpp_link_trace.n) of what
 * was taken, it is the events that never reached the consumer. @param ring the ring
 * @return the events dropped, 0 for NULL */
static inline uint32_t tpp_link_trace_ring_dropped(const tpp_link_trace_ring *ring) {
    return ring != NULL ? ring->dropped : 0u;
}

#ifdef __cplusplus
}
#endif
#endif /* TPP_LINK_LINK_TRACE_RING_H_ */
