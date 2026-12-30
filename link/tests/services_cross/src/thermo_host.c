// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/tests/services_cross/src/thermo_host.c One Thermometer service of the C host of the cross test (thermo_host.h). The numbers are those of Script.kt in runtime-kotlin. @ingroup link_tests */
#include "thermo_host.h"

#include <inttypes.h>
#include <stdio.h>

#include "host_run.h"

#define TOPIC_READINGS 3u
#define REPLAYED 10
#define STORE_SIZE 16
#define MAX_REPLAY 60
#define SLOW_CONSUMER_MS 150u
#define LEAST_REPLAY_MS 1000u /* nine GRANTs at 150 ms each take 1350 ms: a replay that took less had no credit to wait for */
#define TOPIC_BASE 2150
#define STORE_BASE 1000
#define STEP_MS 100

enum {
    PH_IDLE,
    PH_TOPIC,
    PH_CONFIG,
    PH_REPLAY,
    PH_REFUSED,
    PH_OVER
};

static const uint32_t k_asked[2] = {1500u, 50u};
static const uint32_t k_expected[2] = {1500u, 100u};

static const thermo_link_codecs g_codecs = {
    .struct_size = sizeof(thermo_link_codecs),
    .codec_id = TPP_LINK_CODEC_PROTOBUF,
    .publish_reading_request = THERMO_LINK_PUBLISH_READING_REQUEST_CODEC(acme_thermo_v1_PublishReadingRequest_enc, acme_thermo_v1_PublishReadingRequest_dec),
    .configure_reporting_request =
        THERMO_LINK_CONFIGURE_REPORTING_REQUEST_CODEC(acme_thermo_v1_ConfigureReportingRequest_enc, acme_thermo_v1_ConfigureReportingRequest_dec),
    .configure_reporting_response =
        THERMO_LINK_CONFIGURE_REPORTING_RESPONSE_CODEC(acme_thermo_v1_ConfigureReportingResponse_enc, acme_thermo_v1_ConfigureReportingResponse_dec),
    .replay_readings_request = THERMO_LINK_REPLAY_READINGS_REQUEST_CODEC(acme_thermo_v1_ReplayReadingsRequest_enc, acme_thermo_v1_ReplayReadingsRequest_dec),
    .replay_readings_response =
        THERMO_LINK_REPLAY_READINGS_RESPONSE_CODEC(acme_thermo_v1_ReplayReadingsResponse_enc, acme_thermo_v1_ReplayReadingsResponse_dec),
};

/* A reading of the topic: the temperature and the uptime follow its number, which counts from 1. Takes the first three readings after the topic phase began. */
static int32_t on_reading(void *user, const acme_thermo_v1_PublishReadingRequest *m, uint64_t now_ms) {
    thermo_host *h = (thermo_host *)user;
    (void)now_ms;
    int32_t seq = m->reading.centi_celsius - TOPIC_BASE - h->tag;
    if (h->phase != PH_TOPIC || h->readings >= TOPIC_READINGS) {
        return TPP_LINK_OK;
    }
    if (seq < 1 || millis(&m->reading.uptime) != (uint64_t)seq * STEP_MS || (h->readings > 0u && seq <= h->seqs[h->readings - 1u])) {
        host_run_mismatch("%s.PublishReading: temperature %" PRId32 ", uptime %" PRIu64 " ms", h->name, m->reading.centi_celsius, millis(&m->reading.uptime));
        return TPP_LINK_OK;
    }
    h->seqs[h->readings] = seq;
    h->centi[h->readings++] = m->reading.centi_celsius;
    return TPP_LINK_OK;
}

/** The answer of ConfigureReporting: keeps its status and the interval the device took. */
static void on_configure(void *user, int32_t status, const acme_thermo_v1_ConfigureReportingResponse *rep, uint64_t now_ms) {
    thermo_host *h = (thermo_host *)user;
    (void)now_ms;
    h->status = status;
    h->reply_ms = rep != NULL ? (uint32_t)millis(&rep->interval) : 0u; /* rep is NULL unless status is 0 */
    h->done = 1;
}

/* An item of the replay: the stored reading number STORE_SIZE - REPLAYED + items, with the numbers of Script.kt. centi[0] and centi[1] keep the first and the last. */
static int32_t on_item(void *user, uint32_t call_id, const acme_thermo_v1_ReplayReadingsResponse *item, uint64_t now_ms) {
    thermo_host *h = (thermo_host *)user;
    (void)now_ms;
    int32_t index = STORE_SIZE - REPLAYED + (int32_t)h->items;
    (void)call_id;
    if (h->phase != PH_REPLAY || item->reading.centi_celsius != STORE_BASE + h->tag + index || millis(&item->reading.uptime) != (uint64_t)index * STEP_MS) {
        host_run_mismatch("%s.ReplayReadings item %" PRIu32 ": temperature %" PRId32 ", uptime %" PRIu64 " ms", h->name, h->items, item->reading.centi_celsius,
                          millis(&item->reading.uptime));
        return TPP_LINK_OK;
    }
    if (h->items == 0u) {
        h->centi[0] = item->reading.centi_celsius;
    }
    h->centi[1] = item->reading.centi_celsius;
    h->items++;
    return TPP_LINK_OK; /* taken: the poll of the service consumes it, and the GRANT goes out with the next step */
}

/** The end of ReplayReadings: keeps its status. */
static void on_replay_done(void *user, int32_t status, uint64_t now_ms) {
    thermo_host *h = (thermo_host *)user;
    (void)now_ms;
    h->status = status;
    h->done = 1;
}

/// Names the host side of the service and puts it in the hub, before the link exists.
int32_t thermo_host_attach(thermo_host *h, tpp_link_hub *hub, const char *name, int32_t tag) {
    h->name = name;
    h->tag = tag;
    return thermo_link_attach(hub, &h->svc);
}

/// Gives the service its link and codecs and subscribes to the topic of readings.
int32_t thermo_host_use(thermo_host *h, tpp_link *link) {
    int32_t rc = thermo_link_use(&h->svc, link, &g_codecs);
    return rc != TPP_LINK_OK ? rc : thermo_link_on_publish_reading(&h->svc, on_reading, h);
}

/* Says that a call was refused here, and returns whether it is on its way now. WOULD_BLOCK is no refusal: the call is made again at the next turn. */
static int issued(thermo_host *h, const char *member, int32_t rc) {
    if (rc != TPP_LINK_OK && rc != TPP_LINK_E_WOULD_BLOCK) {
        host_run_mismatch("%s.%s: refused here with %" PRId32, h->name, member, rc);
    }
    return rc == TPP_LINK_OK;
}

/** The first phase of the script: once enough readings came, prints them and goes on to ConfigureReporting. */
static void step_topic(thermo_host *h) {
    if (h->readings < TOPIC_READINGS) {
        return;
    }
    printf("host: %s.PublishReading: readings %" PRId32 ", %" PRId32 ", %" PRId32 ", centi-degrees %" PRId32 ", %" PRId32 ", %" PRId32 "\n", h->name,
           h->seqs[0], h->seqs[1], h->seqs[2], h->centi[0], h->centi[1], h->centi[2]);
    h->phase = PH_CONFIG;
}

/** The ConfigureReporting phase: asks for each interval of the script and checks the one the device answered. */
static void step_config(thermo_host *h, uint64_t now) {
    acme_thermo_v1_ConfigureReportingRequest req;
    if (!h->issued) {
        req.interval = from_ms(k_asked[h->turn]);
        h->issued = issued(h, "ConfigureReporting", thermo_link_configure_reporting(&h->svc, &req, on_configure, h, 0u, NULL, now));
        return;
    }
    if (!h->done) {
        return;
    }
    if (h->status != 0 || h->reply_ms != k_expected[h->turn]) {
        host_run_mismatch("%s.ConfigureReporting %" PRIu32 " ms: status %" PRId32 ", interval %" PRIu32 " ms", h->name, k_asked[h->turn], h->status,
                          h->reply_ms);
        return;
    }
    printf("host: %s.ConfigureReporting: %" PRIu32 " ms asked, %" PRIu32 " ms in use\n", h->name, k_asked[h->turn], k_expected[h->turn]);
    h->issued = h->done = 0;
    if (++h->turn == 2) {
        h->phase = PH_REPLAY;
        host_run_poll_every(SLOW_CONSUMER_MS); /* a slow consumer: the device has to wait for credit */
    }
}

/* A replay of ten readings, then one of 61 that the device refuses from inside its start step. */
static void step_replay(thermo_host *h, uint64_t now) {
    acme_thermo_v1_ReplayReadingsRequest req;
    int refused = h->phase == PH_REFUSED;
    if (!h->issued) {
        req.count = refused ? MAX_REPLAY + 1 : REPLAYED;
        h->items = 0u;
        h->began_ms = now;
        h->issued = issued(h, "ReplayReadings", thermo_link_replay_readings(&h->svc, &req, on_item, on_replay_done, h, 0u, NULL, now));
        return;
    }
    if (!h->done) {
        return;
    }
    h->issued = h->done = 0;
    if (!refused && (h->status != 0 || h->items != (uint32_t)REPLAYED)) {
        host_run_mismatch("%s.ReplayReadings gave %" PRIu32 " items, status %" PRId32, h->name, h->items, h->status);
    } else if (!refused && now - h->began_ms < LEAST_REPLAY_MS) {
        host_run_mismatch("%s.ReplayReadings took %" PRIu64 " ms: the slow consumer was not slow", h->name, now - h->began_ms);
    } else if (refused && (h->status != TPP_LINK_STATUS_INVALID_ARGUMENT || h->items != 0u)) {
        host_run_mismatch("%s.ReplayReadings 61: status %" PRId32 ", %" PRIu32 " items", h->name, h->status, h->items);
    } else if (refused) {
        printf("host: %s.ReplayReadings: 61 asked, refused with INVALID_ARGUMENT\n", h->name);
        h->phase = PH_OVER;
    } else {
        printf("host: %s.ReplayReadings: %d items in order, %" PRId32 " to %" PRId32 ", slow consumer, %" PRIu64 " ms\n", h->name, REPLAYED, h->centi[0],
               h->centi[1], now - h->began_ms);
        host_run_poll_every(0u);
        h->phase = PH_REFUSED;
    }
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
            step_config(h, now_ms);
            break;
        case PH_REPLAY:
        case PH_REFUSED:
            step_replay(h, now_ms);
            break;
        default:
            break;
    }
    return h->phase == PH_OVER;
}
