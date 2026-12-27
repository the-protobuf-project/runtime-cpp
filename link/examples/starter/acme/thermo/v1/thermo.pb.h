/* The payload types of thermo.proto (package acme.thermo.v1), by hand: the structs that the generated service code names and the encode and decode
   functions that its CODEC macros take. This file is nanopb's place; write it again for your own proto (see README.md, "Your own service"). */
#ifndef ACME_THERMO_V1_THERMO_PB_H
#define ACME_THERMO_V1_THERMO_PB_H
#include <stddef.h>
#include <stdint.h>
#include <tpp/link.h>

#include "pbc.h"

/** google.protobuf.Duration: seconds and nanoseconds. */
typedef struct google_protobuf_Duration {
    int64_t seconds;
    int32_t nanos;
} google_protobuf_Duration;

/** A field of the struct T for a pbc_msg table: number, kind, member, nested description. */
#define PBC_F(T, num, kind, member, sub) {(num), (kind), (uint16_t)offsetof(T, member), (sub)}

/** The description of the message T from its fields, and its encode and decode functions in the form of tpp_link_codec. */
#define PBC_MESSAGE_OF(T, count_, ...) \
    /** The fields of T. */ \
    static const pbc_field T##_fields[] = {__VA_ARGS__}; \
    /** The description of T. */ \
    static const pbc_msg T##_msg = {count_, T##_fields}; \
    /** Encodes a T (the form of tpp_link_codec). */ \
    static inline int32_t T##_enc(const void *m, uint8_t *o, uint32_t cap, uint32_t *len) { return pbc_encode(&T##_msg, m, o, cap, len); } \
    /** Decodes a T (the form of tpp_link_codec). */ \
    static inline int32_t T##_dec(const uint8_t *in, uint32_t len, void *m) { return pbc_decode(&T##_msg, in, len, m); }

/** The description, encoder and decoder of google_protobuf_Duration. */
PBC_MESSAGE_OF(google_protobuf_Duration, 2u, PBC_F(google_protobuf_Duration, 1, PBC_INT64, seconds, NULL), PBC_F(google_protobuf_Duration, 2, PBC_INT32, nanos, NULL))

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

/** The message Reading: one temperature measurement. */
typedef struct acme_thermo_v1_Reading {
    int32_t centi_celsius;
    google_protobuf_Duration uptime;
} acme_thermo_v1_Reading;
/** The description, encoder and decoder of Reading. */
PBC_MESSAGE_OF(acme_thermo_v1_Reading, 2u, PBC_F(acme_thermo_v1_Reading, 1, PBC_SINT32, centi_celsius, NULL),
               PBC_F(acme_thermo_v1_Reading, 2, PBC_MESSAGE, uptime, &google_protobuf_Duration_msg))

/** The message PublishReadingRequest. */
typedef struct acme_thermo_v1_PublishReadingRequest {
    acme_thermo_v1_Reading reading;
} acme_thermo_v1_PublishReadingRequest;
/** The description, encoder and decoder of PublishReadingRequest. */
PBC_MESSAGE_OF(acme_thermo_v1_PublishReadingRequest, 1u, PBC_F(acme_thermo_v1_PublishReadingRequest, 1, PBC_MESSAGE, reading, &acme_thermo_v1_Reading_msg))

/** The message ConfigureReportingRequest. */
typedef struct acme_thermo_v1_ConfigureReportingRequest {
    google_protobuf_Duration interval;
} acme_thermo_v1_ConfigureReportingRequest;
/** The description, encoder and decoder of ConfigureReportingRequest. */
PBC_MESSAGE_OF(acme_thermo_v1_ConfigureReportingRequest, 1u, PBC_F(acme_thermo_v1_ConfigureReportingRequest, 1, PBC_MESSAGE, interval, &google_protobuf_Duration_msg))

/** The message ConfigureReportingResponse. */
typedef struct acme_thermo_v1_ConfigureReportingResponse {
    google_protobuf_Duration interval;
} acme_thermo_v1_ConfigureReportingResponse;
/** The description, encoder and decoder of ConfigureReportingResponse. */
PBC_MESSAGE_OF(acme_thermo_v1_ConfigureReportingResponse, 1u, PBC_F(acme_thermo_v1_ConfigureReportingResponse, 1, PBC_MESSAGE, interval, &google_protobuf_Duration_msg))

/** The message ReplayReadingsRequest. */
typedef struct acme_thermo_v1_ReplayReadingsRequest {
    int32_t count;
} acme_thermo_v1_ReplayReadingsRequest;
/** The description, encoder and decoder of ReplayReadingsRequest. */
PBC_MESSAGE_OF(acme_thermo_v1_ReplayReadingsRequest, 1u, PBC_F(acme_thermo_v1_ReplayReadingsRequest, 1, PBC_INT32, count, NULL))

/** The message ReplayReadingsResponse. */
typedef struct acme_thermo_v1_ReplayReadingsResponse {
    acme_thermo_v1_Reading reading;
} acme_thermo_v1_ReplayReadingsResponse;
/** The description, encoder and decoder of ReplayReadingsResponse. */
PBC_MESSAGE_OF(acme_thermo_v1_ReplayReadingsResponse, 1u, PBC_F(acme_thermo_v1_ReplayReadingsResponse, 1, PBC_MESSAGE, reading, &acme_thermo_v1_Reading_msg))

/** The message PublishReadingResponse has no field and is never sent: a topic has no reply on the wire. */
typedef struct acme_thermo_v1_PublishReadingResponse {
    char no_fields;
} acme_thermo_v1_PublishReadingResponse;
#endif
