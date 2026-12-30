// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/memory/queue.c In-memory unit queue over caller memory; see
 * queue.h. @ingroup link_memory */
#include "link/drivers/memory/queue.h"

#include <stddef.h>
#include <string.h>

/** Length stored in slot idx. @param q the queue @param idx the slot @return the length
 */
static uint32_t slot_len(const tpp_host_queue *q, uint32_t idx) {
    uint32_t v;
    memcpy(&v, q->mem + (size_t)idx * q->stride, sizeof v);
    return v;
}

/** First data byte of slot idx. @param q the queue @param idx the slot @return the first
 * data byte */
static uint8_t *slot_data(const tpp_host_queue *q, uint32_t idx) {
    return q->mem + (size_t)idx * q->stride + 4u;
}

int32_t tpp_host_queue_init(tpp_host_queue *q, uint8_t *mem, uint32_t mem_len,
                            uint32_t unit_max) {
    if (q == NULL || mem == NULL || unit_max == 0u ||
        unit_max > TPP_HOST_QUEUE_UNIT_LIMIT) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    uint32_t stride = unit_max + 4u;
    if (mem_len / stride == 0u) {
        return TPP_LINK_E_BUFFER_TOO_SMALL;
    }
    q->mem = mem;
    q->slots = mem_len / stride;
    q->stride = stride;
    q->unit_max = unit_max;
    q->head = 0u;
    q->count = 0u;
    q->head_off = 0u;
    return TPP_LINK_OK;
}

int32_t tpp_host_queue_push(tpp_host_queue *q, const uint8_t *unit, uint32_t len) {
    if (q == NULL || unit == NULL || len == 0u || len > q->unit_max) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (q->count >= q->slots) {
        return TPP_LINK_E_WOULD_BLOCK;
    }
    uint32_t idx = (uint32_t)(((uint64_t)q->head + q->count) % q->slots);
    memcpy(q->mem + (size_t)idx * q->stride, &len, sizeof len);
    memcpy(slot_data(q, idx), unit, len);
    q->count++;
    return TPP_LINK_OK;
}

/** Drop the head slot. @param q the queue */
static void pop_head(tpp_host_queue *q) {
    q->head = (q->head + 1u) % q->slots;
    q->count--;
    q->head_off = 0u;
}

int32_t tpp_host_queue_pop_unit(tpp_host_queue *q, uint8_t *buf, uint32_t cap,
                                uint32_t *len) {
    if (q == NULL || len == NULL || (buf == NULL && cap > 0u)) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    *len = 0u;
    if (q->count == 0u) {
        return TPP_LINK_OK;
    }
    uint32_t n = slot_len(q, q->head);
    if (n > q->unit_max || q->head_off > n) {
        return TPP_LINK_E_BAD_STATE;
    }
    n -= q->head_off;
    if (n > cap) {
        return TPP_LINK_E_BUFFER_TOO_SMALL;
    }
    if (n > 0u) {
        memcpy(buf, slot_data(q, q->head) + q->head_off,
               n); /* buf may be NULL when there is no byte */
    }
    pop_head(q);
    *len = n;
    return TPP_LINK_OK;
}

int32_t tpp_host_queue_pop_bytes(tpp_host_queue *q, uint8_t *buf, uint32_t cap,
                                 uint32_t *len) {
    if (q == NULL || len == NULL || (buf == NULL && cap > 0u)) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    *len = 0u;
    while (q->count > 0u && *len < cap) {
        uint32_t n = slot_len(q, q->head);
        if (n > q->unit_max || q->head_off > n) {
            return TPP_LINK_E_BAD_STATE;
        }
        uint32_t left = n - q->head_off;
        uint32_t take = left < cap - *len ? left : cap - *len;
        memcpy(buf + *len, slot_data(q, q->head) + q->head_off, take);
        *len += take;
        if (take == left) {
            pop_head(q);
        } else {
            q->head_off += take;
        }
    }
    return TPP_LINK_OK;
}

uint32_t tpp_host_queue_count(const tpp_host_queue *q) {
    return q == NULL ? 0u : q->count;
}
