// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/badlink/store.c Slot store of the bad link; see impl.h.
 * @ingroup link_tests */
#include <stddef.h>

#include "link/tests/badlink/impl.h"

/** The bytes of slot idx. */
uint8_t *tpp_host_bad_slot_data(const tpp_host_bad *b, uint32_t idx) {
    return b->cfg.data + (size_t)idx * b->cfg.unit_max;
}

/// The first free slot; TPP_HOST_BAD_NONE when all are taken.
uint32_t tpp_host_bad_free_slot(const tpp_host_bad *b) {
    for (uint32_t i = 0u; i < b->cfg.slot_count; i++) {
        if (b->cfg.slots[i].state == TPP_HOST_BAD_FREE) {
            return i;
        }
    }
    return TPP_HOST_BAD_NONE;
}

/// The stored slot that is due now with the earliest due time (the oldest first on a
/// tie); TPP_HOST_BAD_NONE when none is due.
uint32_t tpp_host_bad_pick_due(const tpp_host_bad *b) {
    uint32_t best = TPP_HOST_BAD_NONE;
    for (uint32_t i = 0u; i < b->cfg.slot_count; i++) {
        const tpp_host_bad_slot *s = &b->cfg.slots[i];
        if (s->state == TPP_HOST_BAD_FREE || s->due_ms > b->now_ms) {
            continue;
        }
        if (best == TPP_HOST_BAD_NONE || s->due_ms < b->cfg.slots[best].due_ms ||
            (s->due_ms == b->cfg.slots[best].due_ms && s->seq < b->cfg.slots[best].seq)) {
            best = i;
        }
    }
    return best;
}

/// Frees slot idx, and forgets it as the held one.
void tpp_host_bad_free(tpp_host_bad *b, uint32_t idx) {
    b->cfg.slots[idx].state = TPP_HOST_BAD_FREE;
    b->cfg.slots[idx].len = 0u;
    if (b->held == idx) {
        b->held = TPP_HOST_BAD_NONE;
    }
}

/// The earliest due time of a stored unit; UINT64_MAX when none is stored.
uint64_t tpp_host_bad_next_deadline(const tpp_host_bad *b) {
    uint64_t best = UINT64_MAX;
    if (b == NULL) {
        return best;
    }
    for (uint32_t i = 0u; i < b->cfg.slot_count; i++) {
        if (b->cfg.slots[i].state != TPP_HOST_BAD_FREE && b->cfg.slots[i].due_ms < best) {
            best = b->cfg.slots[i].due_ms;
        }
    }
    return best;
}

/// How many slots hold a unit.
uint32_t tpp_host_bad_stored(const tpp_host_bad *b) {
    uint32_t n = 0u;
    if (b == NULL) {
        return 0u;
    }
    for (uint32_t i = 0u; i < b->cfg.slot_count; i++) {
        n += b->cfg.slots[i].state != TPP_HOST_BAD_FREE ? 1u : 0u;
    }
    return n;
}
