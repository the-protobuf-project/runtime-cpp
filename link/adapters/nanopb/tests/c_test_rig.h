// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/adapters/nanopb/tests/c_test_rig.h The rig of c_test.c: its constants,
 * types and helpers, apart from its tests. @ingroup link_nanopb */
#ifndef LINK_ADAPTERS_NANOPB_TESTS_C_TEST_RIG_H_
#define LINK_ADAPTERS_NANOPB_TESTS_C_TEST_RIG_H_

#include <stdio.h>
#include <string.h>
#include "acme/thermo/v1/thermo.pb.h"
#include "adapter_test.pb.h"
#include "c_test_sample.h"
#include "tpp/link/nanopb.h"
#include "vectors.h"

/** The encode and decode functions of each message of the tests. */
TPP_LINK_NANOPB_DEFINE(tpp_adapter_test_Sample, SAMPLE_MAX_SIZE);
/// Nothing, an empty message.
TPP_LINK_NANOPB_DEFINE(tpp_adapter_test_Nothing, NOTHING_MAX_SIZE);
/// The publish of the example.
TPP_LINK_NANOPB_DEFINE(acme_thermo_v1_PublishReadingRequest, PUBLISH_MAX_SIZE);
/// The call of the example.
TPP_LINK_NANOPB_DEFINE(acme_thermo_v1_ConfigureReportingRequest, CONFIGURE_MAX_SIZE);
/// The stream request of the example.
TPP_LINK_NANOPB_DEFINE(acme_thermo_v1_ReplayReadingsRequest, REPLAY_REQUEST_MAX_SIZE);
/** A bound that a message of the proto cannot reach: the encoder must stop at it, not at
 * the buffer. */
TPP_LINK_NANOPB_DEFINE(tpp_adapter_test_Inner, 3u);

/** The codecs, as the generated codecs struct holds them. */
static const tpp_link_codec k_sample =
    TPP_LINK_NANOPB_CODEC(tpp_adapter_test_Sample, SAMPLE_MAX_SIZE);
/** The codec of Nothing. */
static const tpp_link_codec k_nothing =
    TPP_LINK_NANOPB_CODEC(tpp_adapter_test_Nothing, NOTHING_MAX_SIZE);
/** The codec of ReplayReadingsRequest. */
static const tpp_link_codec k_replay =
    TPP_LINK_NANOPB_CODEC(acme_thermo_v1_ReplayReadingsRequest, REPLAY_REQUEST_MAX_SIZE);
/** The codec of PublishReadingRequest. */
static const tpp_link_codec k_publish =
    TPP_LINK_NANOPB_CODEC(acme_thermo_v1_PublishReadingRequest, PUBLISH_MAX_SIZE);
/** The codec of ConfigureReportingRequest. */
static const tpp_link_codec k_configure =
    TPP_LINK_NANOPB_CODEC(acme_thermo_v1_ConfigureReportingRequest, CONFIGURE_MAX_SIZE);
/** The codec of Inner with a bound of 3 bytes. */
static const tpp_link_codec k_inner_small =
    TPP_LINK_NANOPB_CODEC(tpp_adapter_test_Inner, 3u);

/** How many checks failed. */
static int failures;
/** Counts a failure, and prints its line, when cond is false. */
#define CHECK(cond)   \
    ((cond) ? (void)0 \
            : (void)(printf("FAILED line %d: %s\n", __LINE__, #cond), failures++))

#endif  // LINK_ADAPTERS_NANOPB_TESTS_C_TEST_RIG_H_
