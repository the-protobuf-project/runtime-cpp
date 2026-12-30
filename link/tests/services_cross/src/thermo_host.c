// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/services_cross/src/thermo_host.c One Thermometer service of the C
 * host of the cross test (thermo_host.h): its codecs, the topic of readings and the
 * phases of its script; the two calls are in thermo_host_calls.c. The numbers are those
 * of Script.kt in runtime-kotlin. @ingroup link_tests */
#include "thermo_host.h"

#include <inttypes.h>
#include <stdio.h>

#include "host_run.h"
#include "thermo_host_calls.h"

#define TOPIC_READINGS 3u
#define TOPIC_BASE 2150

static const thermo_link_codecs g_codecs = {
    .struct_size = sizeof(thermo_link_codecs),
    .codec_id = TPP_LINK_CODEC_PROTOBUF,
    .publish_reading_request = THERMO_LINK_PUBLISH_READING_REQUEST_CODEC(
        acme_thermo_v1_PublishReadingRequest_enc,
        acme_thermo_v1_PublishReadingRequest_dec),
    .configure_reporting_request = THERMO_LINK_CONFIGURE_REPORTING_REQUEST_CODEC(
        acme_thermo_v1_ConfigureReportingRequest_enc,
        acme_thermo_v1_ConfigureReportingRequest_dec),
    .configure_reporting_response = THERMO_LINK_CONFIGURE_REPORTING_RESPONSE_CODEC(
        acme_thermo_v1_ConfigureReportingResponse_enc,
        acme_thermo_v1_ConfigureReportingResponse_dec),
    .replay_readings_request = THERMO_LINK_REPLAY_READINGS_REQUEST_CODEC(
        acme_thermo_v1_ReplayReadingsRequest_enc,
        acme_thermo_v1_ReplayReadingsRequest_dec),
    .replay_readings_response = THERMO_LINK_REPLAY_READINGS_RESPONSE_CODEC(
        acme_thermo_v1_ReplayReadingsResponse_enc,
        acme_thermo_v1_ReplayReadingsResponse_dec),
};

/* A reading of the topic: the temperature and the uptime follow its number, which counts
 * from 1. Takes the first three readings after the topic phase began. */
static int32_t on_reading(void *user, const acme_thermo_v1_PublishReadingRequest *m,
                          uint64_t now_ms) {
    thermo_host *h = (thermo_host *)user;
    (void)now_ms;
    int32_t seq = m->reading.centi_celsius - TOPIC_BASE - h->tag;
    if (h->phase != PH_TOPIC || h->readings >= TOPIC_READINGS) {
        return TPP_LINK_OK;
    }
    if (seq < 1 || millis(&m->reading.uptime) != (uint64_t)seq * STEP_MS ||
        (h->readings > 0u && seq <= h->seqs[h->readings - 1u])) {
        host_run_mismatch("%s.PublishReading: temperature %" PRId32 ", uptime %" PRIu64
                          " ms",
                          h->name, m->reading.centi_celsius, millis(&m->reading.uptime));
        return TPP_LINK_OK;
    }
    h->seqs[h->readings] = seq;
    h->centi[h->readings++] = m->reading.centi_celsius;
    return TPP_LINK_OK;
}

/// Names the host side of the service and puts it in the hub, before the link exists.
int32_t thermo_host_attach(thermo_host *h, tpp_link_hub *hub, const char *name,
                           int32_t tag) {
    h->name = name;
    h->tag = tag;
    return thermo_link_attach(hub, &h->svc);
}

/// Gives the service its link and codecs and subscribes to the topic of readings.
int32_t thermo_host_use(thermo_host *h, tpp_link *link) {
    int32_t rc = thermo_link_use(&h->svc, link, &g_codecs);
    return rc != TPP_LINK_OK ? rc
                             : thermo_link_on_publish_reading(&h->svc, on_reading, h);
}

/** The first phase of the script: once enough readings came, prints them and goes on to
 * ConfigureReporting. */
static void step_topic(thermo_host *h) {
    if (h->readings < TOPIC_READINGS) {
        return;
    }
    printf("host: %s.PublishReading: readings %" PRId32 ", %" PRId32 ", %" PRId32
           ", centi-degrees %" PRId32 ", %" PRId32 ", %" PRId32 "\n",
           h->name, h->seqs[0], h->seqs[1], h->seqs[2], h->centi[0], h->centi[1],
           h->centi[2]);
    h->phase = PH_CONFIG;
}

/// One step of the script of the service, by its phase; non-zero when it is over.
int thermo_host_step(thermo_host *h, uint64_t now_ms) {
    switch (h->phase) {
        case PH_IDLE:
            h->phase = PH_TOPIC;
            break; /* the readings of the topic count from now on */
        case PH_TOPIC:
            step_topic(h);
            break;
        case PH_CONFIG:
            thermo_host_step_config(h, now_ms);
            break;
        case PH_REPLAY:
        case PH_REFUSED:
            thermo_host_step_replay(h, now_ms);
            break;
        default:
            break;
    }
    return h->phase == PH_OVER;
}
