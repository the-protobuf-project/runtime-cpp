// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/services_cross/src/thermo_dev.c One Thermometer service of the C
 * device of the cross test (thermo_dev.h). The numbers are those of Script.kt in
 * runtime-kotlin. @ingroup link_tests */
#include "thermo_dev.h"

#include <inttypes.h>
#include <stdio.h>

#include "link/platforms/os/os.h"

#define PUBLISH_PERIOD_MS 200u
#define MIN_INTERVAL_MS 100u
#define MAX_REPLAY 60
#define STORE_SIZE 16u
#define TOPIC_BASE 2150
#define STORE_BASE 1000
#define STEP_MS 100u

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

/* The reading number seq of the topic, and the stored reading number index: the
 * temperature and the uptime follow the number. */
static acme_thermo_v1_Reading reading_of(int32_t base, uint32_t number) {
    acme_thermo_v1_Reading r;
    r.centi_celsius = base + (int32_t)number;
    r.uptime = from_ms((uint64_t)number * STEP_MS);
    return r;
}

/** ConfigureReporting: answers with the interval it will use, then takes it; Busy when
 * the answer could not be queued. */
static int32_t on_configure(void *user, const thermo_link_call_ctx *cx,
                            const acme_thermo_v1_ConfigureReportingRequest *req,
                            uint64_t now_ms) {
    thermo_dev *d = (thermo_dev *)user;
    uint64_t asked = millis(&req->interval);
    uint32_t use = asked < MIN_INTERVAL_MS ? MIN_INTERVAL_MS : (uint32_t)asked;
    acme_thermo_v1_ConfigureReportingResponse rep;
    rep.interval = from_ms(use);
    if (thermo_link_reply_configure_reporting(cx, 0, &rep, now_ms) != TPP_LINK_OK) {
        return TPP_LINK_E_BUSY; /* nothing done: sent again */
    }
    d->interval_ms = use;
    d->configured++;
    printf("device: %s.ConfigureReporting served: %" PRIu64 " ms, now %" PRIu32 " ms\n",
           d->name, asked, use);
    return TPP_LINK_OK;
}

/** The start of ReplayReadings: refuses a count past MAX_REPLAY, else keeps the stream to
 * send its items from the ticks. */
static int32_t on_replay_start(void *user, const thermo_link_call_ctx *cx,
                               const acme_thermo_v1_ReplayReadingsRequest *req,
                               uint64_t now_ms) {
    thermo_dev *d = (thermo_dev *)user;
    uint32_t count;
    if (req->count >
        MAX_REPLAY) { /* the proto says 1..60: refused from inside the start step */
        if (thermo_link_fail_replay_readings(cx, TPP_LINK_STATUS_INVALID_ARGUMENT,
                                             now_ms) != TPP_LINK_OK) {
            return TPP_LINK_E_BUSY;
        }
        d->refused++;
        printf("device: %s.ReplayReadings served: %" PRId32 " (refused)\n", d->name,
               req->count);
        return TPP_LINK_OK;
    }
    if (d->replay.active) {
        return TPP_LINK_E_BUSY; /* one replay at a time: the host sends the request again
                                 */
    }
    count = req->count > 0 ? (uint32_t)req->count : 0u;
    d->replay.cx = *cx;
    d->replay.end = STORE_SIZE;
    d->replay.at = count < STORE_SIZE ? STORE_SIZE - count : 0u;
    d->replay.active = 1;
    d->replayed++;
    printf("device: %s.ReplayReadings served: %" PRId32 "\n", d->name, req->count);
    return TPP_LINK_OK;
}

/** ReplayReadings ended early (cancelled, expired or lost): frees the stream, so the next
 * request is not Busy. */
static void on_replay_ended(void *user, const thermo_link_call_ctx *cx, int32_t status,
                            uint64_t now_ms) {
    thermo_dev *d = (thermo_dev *)user;
    (void)now_ms;
    (void)cx;
    (void)status;
    d->replay.active = 0; /* cancelled, expired or lost: free the state, or every later
                             request is BUSY */
}

static const thermo_link_replay_readings_steps g_steps = {
    .start = on_replay_start, .failed = NULL, .ended = on_replay_ended};

/// Names the device side of the service and puts it in the hub, before the link exists.
int32_t thermo_dev_attach(thermo_dev *d, tpp_link_hub *hub, const char *name,
                          int32_t tag) {
    d->name = name;
    d->tag = tag;
    d->seq = 1u;
    d->interval_ms = PUBLISH_PERIOD_MS;
    return thermo_link_attach(hub, &d->svc);
}

/// Gives the service its link and codecs and serves ConfigureReporting and
/// ReplayReadings.
int32_t thermo_dev_use(thermo_dev *d, tpp_link *link) {
    int32_t rc = thermo_link_use(&d->svc, link, &g_codecs);
    if (rc != TPP_LINK_OK) {
        return rc;
    }
    d->link = link;
    rc = thermo_link_serve_configure_reporting(&d->svc, on_configure, d);
    if (rc != TPP_LINK_OK) {
        return rc;
    }
    rc = thermo_link_serve_replay_readings(&d->svc, &g_steps, d);
    if (rc != TPP_LINK_OK) {
        return rc;
    }
    /* A second serve of one id is refused (INVALID_ARGUMENT) and keeps the first handler.
     */
    if (thermo_link_serve_configure_reporting(&d->svc, on_configure, d) == TPP_LINK_OK) {
        return TPP_LINK_E_BAD_STATE;
    }
    return thermo_link_serve_replay_readings(&d->svc, &g_steps, d) == TPP_LINK_OK
               ? TPP_LINK_E_BAD_STATE
               : TPP_LINK_OK;
}

/** Sends the next stored reading of the replay, and finishes the stream after the last
 * one; a full window waits for the next tick. */
static void send_replay_item(thermo_dev *d, uint64_t now_ms) {
    int32_t rc = TPP_LINK_OK;
    if (d->replay.at < d->replay.end) { /* a send says WOULD_BLOCK while the host has no
                                           room: the next turn tries again */
        acme_thermo_v1_ReplayReadingsResponse item;
        item.reading = reading_of(STORE_BASE + d->tag, d->replay.at);
        rc = thermo_link_send_replay_readings(&d->replay.cx, &item, now_ms);
        if (rc == TPP_LINK_OK) {
            d->replay.at++;
        }
    }
    if (rc == TPP_LINK_OK && d->replay.at == d->replay.end) {
        rc = thermo_link_finish_replay_readings(&d->replay.cx, now_ms);
    }
    if (rc == TPP_LINK_E_NOT_FOUND ||
        (rc == TPP_LINK_OK && d->replay.at == d->replay.end)) {
        d->replay.active = 0; /* NOT_FOUND: the call ended without us */
    }
}

/// Publishes the next reading when it is due and sends the next item of a running replay,
/// while the session is open.
void thermo_dev_tick(thermo_dev *d, uint64_t now_ms) {
    if (tpp_link_get_state(d->link) != TPP_LINK_STATE_OPEN) {
        return;
    }
    if (now_ms >= d->next_ms) {
        acme_thermo_v1_PublishReadingRequest pr;
        pr.reading = reading_of(TOPIC_BASE + d->tag, d->seq);
        if (thermo_link_publish_reading(&d->svc, &pr, now_ms) == TPP_LINK_OK) {
            d->seq++;
            d->published++;
            d->next_ms = now_ms + d->interval_ms;
        } else {
            d->next_ms = now_ms + 5u; /* WOULD_BLOCK or the like: try again soon */
        }
    }
    if (d->replay.active) {
        send_replay_item(d, now_ms);
    }
}

/// Prints the one line of the summary of the device side.
void thermo_dev_summary(const thermo_dev *d) {
    printf("device: %s: ConfigureReporting %" PRIu32 ", ReplayReadings %" PRIu32
           " and %" PRIu32 " refused, %" PRIu32 " readings published\n",
           d->name, d->configured, d->replayed, d->refused, d->published);
}
