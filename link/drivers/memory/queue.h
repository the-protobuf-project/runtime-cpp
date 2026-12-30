// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/memory/queue.h
 * Internal: a ring of fixed-size unit slots in caller memory, used by the in-memory pair
 * (one queue per direction). Slot layout: a 4-byte length, then unit_max bytes. No
 * allocation; every access is checked against the slot.
 * @ingroup link_memory */
#ifndef TPP_HOST_PAIR_QUEUE_H_
#define TPP_HOST_PAIR_QUEUE_H_

#include <stdint.h>

#include "tpp/link.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Largest unit_max a queue accepts, in bytes. */
#define TPP_HOST_QUEUE_UNIT_LIMIT 1048576u

/** Bytes of caller memory for a queue of the given slots, each holding units up to
 * unit_max bytes. */
#define TPP_HOST_QUEUE_MEM(slots, unit_max) \
    ((uint32_t)(slots) * (4u + (uint32_t)(unit_max)))

/** One ring of unit slots over caller memory; head_off is how much of the head unit a
 * stream read already took. */
typedef struct tpp_host_queue {
    uint8_t *mem; /**< the caller memory of the slots */
    /** @{ */ uint32_t slots, stride, unit_max;
    /**< the number of slots, the bytes of one (4 + unit_max), and the largest unit */ /** @} */
    /** @{ */ uint32_t head, count, head_off; /**< the oldest slot, the units queued, and the bytes of the head unit a stream read already took */ /** @} */
} tpp_host_queue;

/** Take mem (mem_len bytes) for units up to unit_max; slots = mem_len / (4 + unit_max).
 * INVALID_ARGUMENT or BUFFER_TOO_SMALL. @param q the queue @param mem the caller memory
 * @param mem_len its bytes @param unit_max the largest unit @return TPP_LINK_OK, or an
 * error code as above */
int32_t tpp_host_queue_init(tpp_host_queue *q, uint8_t *mem, uint32_t mem_len,
                            uint32_t unit_max);

/** Append a copy of one unit (1..unit_max bytes). OK, WOULD_BLOCK when every slot is
 * used, or INVALID_ARGUMENT. @param q the queue @param unit the unit, 1 to unit_max bytes
 * @param len its length @return TPP_LINK_OK, or an error code as above */
int32_t tpp_host_queue_push(tpp_host_queue *q, const uint8_t *unit, uint32_t len);

/** Take the head unit whole into buf. *len = 0 when empty; BUFFER_TOO_SMALL (unit kept)
 * when cap is below its length. @param q the queue @param buf receives the unit
 * @param cap the size of buf @param len receives its length, 0 when empty @return
 * TPP_LINK_OK, or an error code as above */
int32_t tpp_host_queue_pop_unit(tpp_host_queue *q, uint8_t *buf, uint32_t cap,
                                uint32_t *len);

/** Take up to cap bytes across unit borders (a byte stream); a unit may be consumed in
 * several calls. *len = 0 when empty. @param q the queue @param buf receives the bytes
 * @param cap the size of buf @param len receives the count, 0 when empty @return
 * TPP_LINK_OK, or an error code as above */
int32_t tpp_host_queue_pop_bytes(tpp_host_queue *q, uint8_t *buf, uint32_t cap,
                                 uint32_t *len);

/** Units waiting (a partly read unit counts). @param q the queue @return units waiting (a
 * partly read unit counts) */
uint32_t tpp_host_queue_count(const tpp_host_queue *q);

#ifdef __cplusplus
}
#endif

#endif /* TPP_HOST_PAIR_QUEUE_H_ */
