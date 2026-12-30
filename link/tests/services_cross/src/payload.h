// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/tests/services_cross/src/payload.h The messages of the cases and their codecs for the generated service headers, by hand (no nanopb): the structs the generated code names and the
   enc and dec functions that the CODEC macros of the generated headers take. One group of macros for each proto package (acme_thermo_v1, acme_a_v1...). @ingroup link_tests */
#ifndef SERVICES_CROSS_PAYLOAD_H
#define SERVICES_CROSS_PAYLOAD_H
#include <stddef.h>
#include <stdint.h>
#include <tpp/link.h>

#include "pb.h"

/** google.protobuf.Duration: seconds and nanoseconds. */
typedef struct google_protobuf_Duration {
    int64_t seconds;
    int32_t nanos;
} google_protobuf_Duration;

/** A field of struct T for a pb_msg table: number, kind, member, nested description. */
#define PB_F(T, num, kind, member, sub) {(num), (kind), (uint16_t)offsetof(T, member), (sub)}

/** The description of the message T from its fields, and its encode and decode functions in the form of tpp_link_codec. */
#define PB_MESSAGE_OF(T, count_, ...)                                                       \
    /** The fields of T. */                                                                 \
    static const pb_field T##_fields[] = {__VA_ARGS__};                                     \
    /** The description of T. */                                                            \
    static const pb_msg T##_msg = {count_, T##_fields};                                     \
    /** Encodes a T (the form of tpp_link_codec). */                                        \
    static inline int32_t T##_enc(const void *m, uint8_t *o, uint32_t cap, uint32_t *len) { \
        return pb_encode(&T##_msg, m, o, cap, len);                                         \
    }                                                                                       \
    /** Decodes a T (the form of tpp_link_codec). */                                        \
    static inline int32_t T##_dec(const uint8_t *in, uint32_t len, void *m) {               \
        return pb_decode(&T##_msg, in, len, m);                                             \
    }

/** The description, encoder and decoder of google_protobuf_Duration. */
PB_MESSAGE_OF(google_protobuf_Duration, 2u, PB_F(google_protobuf_Duration, 1, PB_INT64, seconds, NULL),
              PB_F(google_protobuf_Duration, 2, PB_INT32, nanos, NULL))

/** The milliseconds of a Duration. */
static inline uint64_t millis(const google_protobuf_Duration *d) {
    return (uint64_t)d->seconds * 1000u + (uint64_t)d->nanos / 1000000u;
}
/** The Duration of some milliseconds. */
static inline google_protobuf_Duration from_ms(uint64_t ms) {
    google_protobuf_Duration d;
    d.seconds = (int64_t)(ms / 1000u);
    d.nanos = (int32_t)(ms % 1000u * 1000000u);
    return d;
}

/** The description of a Duration, for a field of kind PB_MESSAGE. */
#define PB_DURATION &google_protobuf_Duration_msg

/** The messages of a Thermometer service in the package P. */
#define PAYLOAD_THERMOMETER(P)                                                                                                                  \
    /** The message Reading. */                                                                                                                 \
    typedef struct P##_Reading {                                                                                                                \
        int32_t centi_celsius;                                                                                                                  \
        google_protobuf_Duration uptime;                                                                                                        \
    } P##_Reading;                                                                                                                              \
    PB_MESSAGE_OF(P##_Reading, 2u, PB_F(P##_Reading, 1, PB_SINT32, centi_celsius, NULL), PB_F(P##_Reading, 2, PB_MESSAGE, uptime, PB_DURATION)) \
    /** The message PublishReadingRequest. */                                                                                                   \
    typedef struct P##_PublishReadingRequest {                                                                                                  \
        P##_Reading reading;                                                                                                                    \
    } P##_PublishReadingRequest;                                                                                                                \
    PB_MESSAGE_OF(P##_PublishReadingRequest, 1u, PB_F(P##_PublishReadingRequest, 1, PB_MESSAGE, reading, &P##_Reading_msg))                     \
    /** The message ConfigureReportingRequest. */                                                                                               \
    typedef struct P##_ConfigureReportingRequest {                                                                                              \
        google_protobuf_Duration interval;                                                                                                      \
    } P##_ConfigureReportingRequest;                                                                                                            \
    PB_MESSAGE_OF(P##_ConfigureReportingRequest, 1u, PB_F(P##_ConfigureReportingRequest, 1, PB_MESSAGE, interval, PB_DURATION))                 \
    /** The message ConfigureReportingResponse. */                                                                                              \
    typedef struct P##_ConfigureReportingResponse {                                                                                             \
        google_protobuf_Duration interval;                                                                                                      \
    } P##_ConfigureReportingResponse;                                                                                                           \
    PB_MESSAGE_OF(P##_ConfigureReportingResponse, 1u, PB_F(P##_ConfigureReportingResponse, 1, PB_MESSAGE, interval, PB_DURATION))               \
    /** The message ReplayReadingsRequest. */                                                                                                   \
    typedef struct P##_ReplayReadingsRequest {                                                                                                  \
        int32_t count;                                                                                                                          \
    } P##_ReplayReadingsRequest;                                                                                                                \
    PB_MESSAGE_OF(P##_ReplayReadingsRequest, 1u, PB_F(P##_ReplayReadingsRequest, 1, PB_INT32, count, NULL))                                     \
    /** The message ReplayReadingsResponse. */                                                                                                  \
    typedef struct P##_ReplayReadingsResponse {                                                                                                 \
        P##_Reading reading;                                                                                                                    \
    } P##_ReplayReadingsResponse;                                                                                                               \
    PB_MESSAGE_OF(P##_ReplayReadingsResponse, 1u, PB_F(P##_ReplayReadingsResponse, 1, PB_MESSAGE, reading, &P##_Reading_msg))

/** The messages of a Device service in the package P: a request with no field, and a reply with the uptime. */
#define PAYLOAD_DEVICE(P)                                       \
    /** The message ReportUptimeRequest. */                     \
    typedef struct P##_ReportUptimeRequest {                    \
        char no_fields;                                         \
    } P##_ReportUptimeRequest;                                  \
    PB_MESSAGE_OF(P##_ReportUptimeRequest, 0u, {0, 0, 0, NULL}) \
    /** The message ReportUptimeResponse. */                    \
    typedef struct P##_ReportUptimeResponse {                   \
        google_protobuf_Duration uptime;                        \
    } P##_ReportUptimeResponse;                                 \
    PB_MESSAGE_OF(P##_ReportUptimeResponse, 1u, PB_F(P##_ReportUptimeResponse, 1, PB_MESSAGE, uptime, PB_DURATION))
#endif
