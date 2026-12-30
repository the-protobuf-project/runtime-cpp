// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/badlink/fate.c The fates of one unit in the bad link: drop, corrupt,
 * repeat, reorder, delay; see badlink.h. @ingroup link_tests */
#include <string.h>

#include "link/tests/badlink/impl.h"
#include "link/tests/badlink/rng.h"

/* Let the held unit go: it is ready at due_ms, after everything stored so far. */
static void release_held(tpp_host_bad *b, uint64_t due_ms) {
    if (b->held != TPP_HOST_BAD_NONE) {
        tpp_host_bad_slot *h = &b->cfg.slots[b->held];
        h->state = TPP_HOST_BAD_READY;
        h->due_ms = due_ms;
        h->seq = b->seq++;
        b->held = TPP_HOST_BAD_NONE;
    }
}

/* The extra delay of a delayed unit, evenly in delay_min_ms .. delay_max_ms. */
static uint64_t draw_delay(tpp_host_bad *b) {
    uint32_t lo = b->cfg.delay_min_ms;
    uint32_t span = b->cfg.delay_max_ms > lo ? b->cfg.delay_max_ms - lo : 0u;
    uint32_t extra = span == UINT32_MAX ? tpp_host_rng_next(&b->rng)
                                        : tpp_host_rng_below(&b->rng, span + 1u);
    return (uint64_t)lo + extra;
}

/* Store a copy of slot idx in a free slot, ready at due_ms; counts a skip when there is
 * no room. */
static void store_repeat(tpp_host_bad *b, uint32_t idx, uint32_t len, uint64_t due_ms) {
    uint32_t c = tpp_host_bad_free_slot(b);
    if (c == TPP_HOST_BAD_NONE) {
        b->counters.repeat_skipped++;
        return;
    }
    memcpy(tpp_host_bad_slot_data(b, c), tpp_host_bad_slot_data(b, idx), len);
    b->cfg.slots[c].len = len;
    b->cfg.slots[c].state = TPP_HOST_BAD_READY;
    b->cfg.slots[c].due_ms = due_ms;
    b->cfg.slots[c].seq = b->seq++;
    b->counters.repeated++;
}

/// Draws the fate of the unit in slot idx: dropped, corrupted, delayed, held back to
/// reorder and repeated, each by its rate, and counts it.
void tpp_host_bad_ingest(tpp_host_bad *b, uint32_t idx, uint32_t len) {
    const tpp_host_bad_rates *r = &b->cfg.rates;
    uint32_t drop = tpp_host_rng_permille(&b->rng, r->drop);
    uint32_t corrupt = tpp_host_rng_permille(&b->rng, r->corrupt);
    uint32_t repeat = tpp_host_rng_permille(&b->rng, r->repeat);
    uint32_t reorder = tpp_host_rng_permille(&b->rng, r->reorder);
    uint32_t delay = tpp_host_rng_permille(&b->rng, r->delay);
    tpp_host_bad_slot *s = &b->cfg.slots[idx];
    b->counters.in++;
    if (drop != 0u) {
        b->counters.dropped++;
        s->state = TPP_HOST_BAD_FREE;
        release_held(b, b->now_ms);
        return;
    }
    s->len = len;
    s->state = TPP_HOST_BAD_READY;
    if (corrupt != 0u && len > 0u) {
        uint32_t pos = tpp_host_rng_below(&b->rng, len);
        tpp_host_bad_slot_data(b, idx)[pos] ^=
            (uint8_t)(1u + tpp_host_rng_below(&b->rng, 255u));
        b->counters.corrupted++;
    }
    uint64_t due = b->now_ms;
    if (delay != 0u) {
        due += draw_delay(b);
        b->counters.delayed += reorder != 0u ? 0u : 1u;
    }
    if (reorder != 0u) {
        release_held(b, b->now_ms);
        s->state = TPP_HOST_BAD_HELD;
        s->due_ms = b->now_ms + b->cfg.reorder_hold_ms;
        s->seq = b->seq++;
        b->held = idx;
        b->counters.reordered++;
        if (repeat != 0u) {
            store_repeat(b, idx, len, b->now_ms);
        }
        return;
    }
    s->due_ms = due;
    s->seq = b->seq++;
    if (repeat != 0u) {
        store_repeat(b, idx, len, due);
    }
    release_held(b, due);
}
