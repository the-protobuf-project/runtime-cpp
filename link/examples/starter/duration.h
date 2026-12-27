/* The milliseconds of nanopb's google_protobuf_Duration and back, for the device and the host (C and C++: plain inline functions). */
#ifndef STARTER_DURATION_H
#define STARTER_DURATION_H
#include <stdint.h>

#include "google/protobuf/duration.pb.h"

/** The milliseconds of a Duration (0 for a negative one). */
static inline uint64_t duration_ms(const google_protobuf_Duration *d) {
    return d->seconds < 0 || d->nanos < 0 ? 0u : (uint64_t)d->seconds * 1000u + (uint64_t)d->nanos / 1000000u;
}

/** The Duration of some milliseconds. */
static inline google_protobuf_Duration duration_of_ms(uint64_t ms) {
    google_protobuf_Duration d;
    d.seconds = (int64_t)(ms / 1000u);
    d.nanos = (int32_t)(ms % 1000u * 1000000u);
    return d;
}
#endif
