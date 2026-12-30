// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/onelink/thermo_codecs.h The codecs of the five payload types of
   thermo.proto over nanopb's messages (as the starter's codecs.h): include it once in a
   .c file, after the generated Thermometer.service.h of the role (the sizes are the
   generated bounds). The device and the host of this folder both do. Not shipped.
   @ingroup updates_onelink */
#ifndef TPP_UPDATES_ONELINK_THERMO_CODECS_H_
#define TPP_UPDATES_ONELINK_THERMO_CODECS_H_
#include "tpp/link/nanopb.h"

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
