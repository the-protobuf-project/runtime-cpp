// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/examples/starter/codecs.h The codecs of the five payload types of
   thermo.proto over nanopb's messages and the adapter (docs/nanopb.md of the link
   repository): the lines that join the generated service API to nanopb. Include it once
   in a .c file, after thermo.service.h (the sizes are the generated bounds); the device
   and the host both do. @ingroup link_examples */
#ifndef STARTER_CODECS_H
#define STARTER_CODECS_H
#include "tpp/link/nanopb.h"

/* One DEFINE for each payload type: the encode and decode functions over nanopb, and the
 * check that nanopb's struct holds the generated bound. */
/** The encode and decode functions of PublishReadingRequest, and the size check. */
TPP_LINK_NANOPB_DEFINE(acme_thermo_v1_PublishReadingRequest,
                       THERMO_LINK_PUBLISH_READING_REQUEST_MAX_SIZE);
/** The encode and decode functions of ConfigureReportingRequest, and the size check. */
TPP_LINK_NANOPB_DEFINE(acme_thermo_v1_ConfigureReportingRequest,
                       THERMO_LINK_CONFIGURE_REPORTING_REQUEST_MAX_SIZE);
/** The encode and decode functions of ConfigureReportingResponse, and the size check. */
TPP_LINK_NANOPB_DEFINE(acme_thermo_v1_ConfigureReportingResponse,
                       THERMO_LINK_CONFIGURE_REPORTING_RESPONSE_MAX_SIZE);
/** The encode and decode functions of ReplayReadingsRequest, and the size check. */
TPP_LINK_NANOPB_DEFINE(acme_thermo_v1_ReplayReadingsRequest,
                       THERMO_LINK_REPLAY_READINGS_REQUEST_MAX_SIZE);
/** The encode and decode functions of ReplayReadingsResponse, and the size check. */
TPP_LINK_NANOPB_DEFINE(acme_thermo_v1_ReplayReadingsResponse,
                       THERMO_LINK_REPLAY_READINGS_RESPONSE_MAX_SIZE);

/** The codecs of the service Thermometer: the generated struct, filled with the adapter's
 * codecs. */
static const thermo_link_codecs g_codecs = {
    .struct_size = sizeof(thermo_link_codecs),
    .codec_id = TPP_LINK_CODEC_PROTOBUF,
    .publish_reading_request =
        TPP_LINK_NANOPB_CODEC(acme_thermo_v1_PublishReadingRequest,
                              THERMO_LINK_PUBLISH_READING_REQUEST_MAX_SIZE),
    .configure_reporting_request =
        TPP_LINK_NANOPB_CODEC(acme_thermo_v1_ConfigureReportingRequest,
                              THERMO_LINK_CONFIGURE_REPORTING_REQUEST_MAX_SIZE),
    .configure_reporting_response =
        TPP_LINK_NANOPB_CODEC(acme_thermo_v1_ConfigureReportingResponse,
                              THERMO_LINK_CONFIGURE_REPORTING_RESPONSE_MAX_SIZE),
    .replay_readings_request =
        TPP_LINK_NANOPB_CODEC(acme_thermo_v1_ReplayReadingsRequest,
                              THERMO_LINK_REPLAY_READINGS_REQUEST_MAX_SIZE),
    .replay_readings_response =
        TPP_LINK_NANOPB_CODEC(acme_thermo_v1_ReplayReadingsResponse,
                              THERMO_LINK_REPLAY_READINGS_RESPONSE_MAX_SIZE),
};
#endif
