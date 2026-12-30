// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/adapters/nanopb/tests/starter_codecs.c The codecs of the payload types of
   the starter over the adapter, as the application's file that fills the generated
   thermo_link_codecs would write them. It is the code that the size table of README.md
   measures (-DTPP_STARTER_ONE: one message only) and what the cross builds compile. The
   bounds are those of protoc-gen-link for the starter (vectors.h). @ingroup link_nanopb
 */
#include "acme/thermo/v1/thermo.pb.h"
#include "tpp/link/nanopb.h"
#include "vectors.h"

TPP_LINK_NANOPB_DEFINE(acme_thermo_v1_PublishReadingRequest, PUBLISH_MAX_SIZE);

/* NOLINTBEGIN(misc-use-internal-linkage): the size table of README.md reads these
 * symbols. */
/** The codec of PublishReadingRequest. */
const tpp_link_codec tpp_starter_publish =
    TPP_LINK_NANOPB_CODEC(acme_thermo_v1_PublishReadingRequest, PUBLISH_MAX_SIZE);

#ifndef TPP_STARTER_ONE
TPP_LINK_NANOPB_DEFINE(acme_thermo_v1_ConfigureReportingRequest, CONFIGURE_MAX_SIZE);
TPP_LINK_NANOPB_DEFINE(acme_thermo_v1_ConfigureReportingResponse, CONFIGURE_MAX_SIZE);
TPP_LINK_NANOPB_DEFINE(acme_thermo_v1_ReplayReadingsRequest, REPLAY_REQUEST_MAX_SIZE);
TPP_LINK_NANOPB_DEFINE(acme_thermo_v1_ReplayReadingsResponse, REPLAY_RESPONSE_MAX_SIZE);

/** The codec of ConfigureReportingRequest. */
const tpp_link_codec tpp_starter_configure_request =
    TPP_LINK_NANOPB_CODEC(acme_thermo_v1_ConfigureReportingRequest, CONFIGURE_MAX_SIZE);
/** The codec of ConfigureReportingResponse. */
const tpp_link_codec tpp_starter_configure_response =
    TPP_LINK_NANOPB_CODEC(acme_thermo_v1_ConfigureReportingResponse, CONFIGURE_MAX_SIZE);
/** The codec of ReplayReadingsRequest. */
const tpp_link_codec tpp_starter_replay_request =
    TPP_LINK_NANOPB_CODEC(acme_thermo_v1_ReplayReadingsRequest, REPLAY_REQUEST_MAX_SIZE);
/** The codec of ReplayReadingsResponse. */
const tpp_link_codec tpp_starter_replay_response = TPP_LINK_NANOPB_CODEC(
    acme_thermo_v1_ReplayReadingsResponse, REPLAY_RESPONSE_MAX_SIZE);
#endif
/* NOLINTEND(misc-use-internal-linkage) */
