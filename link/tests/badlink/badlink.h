// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/badlink/badlink.h
 * A seeded bad link: wraps ONE direction of any transport (send or receive) and, from a
 * seed and per-mille rates, drops, repeats, reorders, delays and corrupts units. Wrap
 * each direction you want to spoil with its own badlink. The other direction passes
 * straight through. The facts of the wrapper are the inner ones: lower the flags in the
 * ops you get back if the spoiled medium claims less.
 *
 * Time is an argument: call tpp_host_bad_advance(b, now_ms) before each pump step
 * (virtual or real milliseconds, never backwards). Given the same seed, rates, inputs and
 * times, the deliveries are the same, on any platform.
 *
 * Fates, drawn in this order for every unit (five draws, whatever the rates): drop (the
 * unit is gone), corrupt (one byte is xor-ed with a non-zero mask; the length never
 * changes), repeat (a second copy follows it), reorder (the unit is held until the next
 * unit arrived and is delivered after it, or after reorder_hold_ms), delay (delay_min_ms
 * .. delay_max_ms added). It invents no unit: every delivery is a unit of the input,
 * maybe corrupted, at most twice. Units wait in caller memory (slots of unit_max bytes).
 * A unit handed to send is taken (OK) once it is stored; when every slot is used send
 * answers WOULD_BLOCK. On the send side a unit the inner transport refuses stays stored
 * and goes first on the next advance or send; on the receive side units are pulled from
 * the inner transport only while a slot is free. No allocation, no globals.
 * @ingroup link_tests */
#ifndef TPP_HOST_BADLINK_BADLINK_H_
#define TPP_HOST_BADLINK_BADLINK_H_

#include <stdint.h>

#include "tpp/link/transport.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Direction to spoil: what the wrapper's send hands to the inner transport. */
#define TPP_HOST_BAD_SEND 0u
/** Direction to spoil: what the wrapper's receive takes from the inner transport. */
#define TPP_HOST_BAD_RECEIVE 1u
/** Slot state: free. */
#define TPP_HOST_BAD_FREE 0u
/** Slot state: stored, deliverable when due. */
#define TPP_HOST_BAD_READY 1u
/** Slot state: stored for a reorder, deliverable after the next unit or when due. */
#define TPP_HOST_BAD_HELD 2u

/** Probabilities in per mille (0..1000) of each fate, per unit. */
typedef struct tpp_host_bad_rates {
    uint32_t drop, repeat, reorder, delay, corrupt;
} tpp_host_bad_rates;

/** What the bad link did, counted from init. */
typedef struct tpp_host_bad_counters {
    uint64_t in; /* units taken from the caller (send) or the inner transport (receive) */
    uint64_t out; /* units delivered to the inner transport (send) or to the caller
                     (receive) */
    uint64_t dropped, repeated, reordered, delayed, corrupted;
    uint64_t repeat_skipped; /* a repeat chosen but no free slot for the copy */
    uint64_t refused;        /* send answered WOULD_BLOCK: no free slot */
    uint64_t send_errors;    /* the inner send failed with a negative error other than
                                WOULD_BLOCK; the unit was dropped */
} tpp_host_bad_counters;

/** One storage slot: the caller gives an array of them (state is TPP_HOST_BAD_*); the
 * bytes live in the data block. */
typedef struct tpp_host_bad_slot {
    uint64_t due_ms, seq;
    uint32_t len, state;
} tpp_host_bad_slot;

/** What the caller gives. slots hold slot_count units of up to unit_max bytes each in
 * data (slot_count * unit_max <= data_len). */
typedef struct tpp_host_bad_config {
    tpp_link_transport_ops inner; /* the transport to wrap; copied */
    uint32_t direction;           /* TPP_HOST_BAD_SEND or TPP_HOST_BAD_RECEIVE */
    uint64_t seed;
    tpp_host_bad_rates rates;
    uint32_t delay_min_ms,
        delay_max_ms; /* the extra delay of a delayed unit, drawn evenly in this range */
    uint32_t
        reorder_hold_ms; /* a held unit is released after this long if no unit follows */
    tpp_host_bad_slot *slots;
    uint32_t slot_count;
    uint8_t *data;
    uint32_t data_len, unit_max;
} tpp_host_bad_config;

/** The bad link; it lives in caller memory and must outlive the ops taken from it. */
typedef struct tpp_host_bad {
    tpp_host_bad_config cfg;
    tpp_host_bad_counters counters;
    uint64_t rng, now_ms, seq;
    uint32_t held; /* index of the slot waiting for a reorder, or UINT32_MAX */
} tpp_host_bad;

/** Check the configuration and start; INVALID_ARGUMENT (null, rate above 1000, no slot)
 * or BUFFER_TOO_SMALL (data block). */
int32_t tpp_host_bad_init(tpp_host_bad *b, const tpp_host_bad_config *cfg);

/** Fill out with the wrapped operations (user = b; mtu and flags of the inner transport).
 */
int32_t tpp_host_bad_ops(tpp_host_bad *b, tpp_link_transport_ops *out);

/** Time is now (it never goes back). On the send side units that are due go to the inner
 * transport; returns its first error or OK. */
int32_t tpp_host_bad_advance(tpp_host_bad *b, uint64_t now_ms);

/** The earliest due time of a stored unit, or UINT64_MAX when none is stored (a time
 * already past: deliverable now). */
uint64_t tpp_host_bad_next_deadline(const tpp_host_bad *b);

/** Units stored now. */
uint32_t tpp_host_bad_stored(const tpp_host_bad *b);

/** Copy the counters to out. */
void tpp_host_bad_stats(const tpp_host_bad *b, tpp_host_bad_counters *out);

#ifdef __cplusplus
}
#endif

#endif /* TPP_HOST_BADLINK_BADLINK_H_ */
