// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/examples/starter/duration.h The milliseconds of nanopb's
 * google_protobuf_Duration and back, for the device and the host (C and C++: plain inline
 * functions). @ingroup link_examples */
#ifndef STARTER_DURATION_H
#define STARTER_DURATION_H
#include <stdint.h>

#include "google/protobuf/duration.pb.h"

/** The milliseconds of a Duration (0 for a negative one). */
static inline uint64_t duration_ms(const google_protobuf_Duration *d) {
    return d->seconds < 0 || d->nanos < 0
               ? 0u
               : (uint64_t)d->seconds * 1000u + (uint64_t)d->nanos / 1000000u;
}

/**
 * 1 when d is a Duration of the contract from min_ms to max_ms, the limits included,
 * counted to the nanosecond; 0 when it is below, above, negative (a negative field in
 * either part), a nanos field of one second or more, or missing (all fields zero).
 * Nothing is rounded.
 */
static inline int duration_within_ms(const google_protobuf_Duration *d, uint64_t min_ms,
                                     uint64_t max_ms) {
    uint64_t ns;
    if (d->seconds < 0 || d->nanos < 0 || d->nanos >= 1000000000 ||
        (uint64_t)d->seconds > max_ms / 1000u + 1u) {
        return 0;
    }
    ns = (uint64_t)d->seconds * 1000000000u + (uint64_t)d->nanos;
    return ns >= min_ms * 1000000u && ns <= max_ms * 1000000u;
}

/** The Duration of some milliseconds. */
static inline google_protobuf_Duration duration_of_ms(uint64_t ms) {
    google_protobuf_Duration d;
    d.seconds = (int64_t)(ms / 1000u);
    d.nanos = (int32_t)(ms % 1000u * 1000000u);
    return d;
}
#endif
