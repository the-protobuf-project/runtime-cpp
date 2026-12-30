// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/adapters/nanopb/tests/vectors.h The bytes of tests/vector.txtpb as protoc
 * --encode writes them (tests/regen.sh checks this line), and the bounds of the messages
 * of the tests. @ingroup link_nanopb */
#ifndef TPP_LINK_NANOPB_TESTS_VECTORS_H
#define TPP_LINK_NANOPB_TESTS_VECTORS_H

/** The hex of the Sample of vector.txtpb. */
#define VECTOR_HEX                                                                       \
    "08ac0210feffffffffffffffff011805250000c03f2a06746865726d6f32030102ff3a0d010203ffff" \
    "ffffffffffffff014204080d10014a0208024a0210015002"

/* The bounds that the sizes of docs/generator.md section 8 give the messages of
 * adapter_test.proto (nanopb's TYPE_size is 8, 143 and 0). */
/** Inner: sint32 (1 + 5) and bool (1 + 1). */
#define INNER_MAX_SIZE 8u
/** Sample: id 6, stamp 11, offset 6, ratio 5, name 18, data 10, values (packed: 1 + 1 + 5
 * * 10) 52, inner 10, items 2 * (1 + 1 + 8) = 20, mode 2. */
#define SAMPLE_MAX_SIZE 140u
/** Nothing: no fields. */
#define NOTHING_MAX_SIZE 0u

/* The bounds that protoc-gen-link writes for the starter (THERMO_LINK_*_MAX_SIZE in
 * link/examples/starter/golden/starter_device/acme/thermo/v1/thermo.service.h.golden). */
/** PublishReadingRequest. */
#define PUBLISH_MAX_SIZE 30u
/** ConfigureReportingRequest and ConfigureReportingResponse. */
#define CONFIGURE_MAX_SIZE 24u
/** ReplayReadingsRequest: count is 1 to 60. */
#define REPLAY_REQUEST_MAX_SIZE 2u
/** ReplayReadingsResponse. */
#define REPLAY_RESPONSE_MAX_SIZE 30u

#endif /* TPP_LINK_NANOPB_TESTS_VECTORS_H */
