// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/examples/starter/device.c The device of device.h. No platform call: the clock, the temperature and the notes are the hooks of device_config. The handlers of the service are given the time (now_ms); the
   replay is sent from its start step and from its ready step, which the service runs after a send that found no room: no turn retries it. @ingroup link_examples */
#include "device.h"

#include <string.h>

#include "codecs.h"
#include "duration.h"
#include "link.table.h"

#define CALL_SLACK_MS 20u /* how soon to come back while a publish waits for room, or the transport is not ready */
#define STREAM_WINDOW 2u
#define SLOTS_RX_TX 2u
#define MAX_CALLS 4u

/** The time now, from the clock the application gave. */
static uint64_t now_of(const device *d) {
    return d->cfg.now_ms(d->cfg.user);
}

/** Gives a note of kind with a and b to the application, when it asked for notes. */
static void note(const device *d, uint32_t kind, int64_t a, int64_t b) {
    device_note n;
    n.kind = kind;
    n.a = a;
    n.b = b;
    if (d->cfg.on_note != NULL) {
        d->cfg.on_note(d->cfg.user, &n);
    }
}

/* ConfigureReporting: an interval from 100 ms to 60 s, the limits included, is the one in use and is answered as asked, to the nanosecond. Any other, or none, is INVALID_ARGUMENT
   with no response, and nothing changes: the interval in use stays (decided 2026-12-28). A reply that cannot be queued is BUSY: sent again. */
static int32_t on_configure(void *user, const thermo_link_call_ctx *cx, const acme_thermo_v1_ConfigureReportingRequest *req, uint64_t now_ms) {
    device *d = (device *)user;
    uint64_t asked = duration_ms(&req->interval);
    acme_thermo_v1_ConfigureReportingResponse rep;
    int refused = !req->has_interval || !duration_within_ms(&req->interval, DEVICE_MIN_INTERVAL_MS, DEVICE_MAX_INTERVAL_MS);
    memset(&rep, 0, sizeof rep);
    if (!refused) {
        rep.has_interval = true;
        rep.interval = req->interval;
    }
    if (thermo_link_reply_configure_reporting(cx, refused ? TPP_LINK_STATUS_INVALID_ARGUMENT : 0, &rep, now_ms) != TPP_LINK_OK) {
        return TPP_LINK_E_BUSY;
    }
    if (refused) {
        note(d, DEVICE_NOTE_CONFIGURE_REFUSED, (int64_t)asked, 0);
        return TPP_LINK_OK;
    }
    d->interval_ms = (uint32_t)asked;
    d->next_ms = now_ms + asked; /* the new interval counts from the answer */
    note(d, DEVICE_NOTE_CONFIGURED, (int64_t)asked, (int64_t)asked);
    return TPP_LINK_OK;
}

/* ReplayReadings, start: the count must be 1..60; one replay at a time (BUSY: the host sends the request again). The readings are copied, oldest first. */
static void replay_pump(device *d, uint64_t now);
/** ReplayReadings starts: InvalidArgument for a count outside 1 to DEVICE_RING; otherwise the newest readings, at most as many as are held, go out. */
static int32_t on_replay_start(void *user, const thermo_link_call_ctx *cx, const acme_thermo_v1_ReplayReadingsRequest *req, uint64_t now_ms) {
    device *d = (device *)user;
    uint32_t held = d->total < DEVICE_RING ? d->total : DEVICE_RING, n;
    if (req->count < 1 || req->count > (int32_t)DEVICE_RING) { /* the proto says 1..60: refused from inside the start step */
        if (thermo_link_fail_replay_readings(cx, TPP_LINK_STATUS_INVALID_ARGUMENT, now_ms) != TPP_LINK_OK) {
            return TPP_LINK_E_BUSY;
        }
        note(d, DEVICE_NOTE_REPLAY_REFUSED, req->count, 0);
        return TPP_LINK_OK;
    }
    if (d->replay.active) {
        return TPP_LINK_E_BUSY;
    }
    n = (uint32_t)req->count < held ? (uint32_t)req->count : held;
    for (uint32_t i = 0u; i < n; i++) {
        d->replay.items[i] = d->ring[(d->total - n + i) % DEVICE_RING];
    }
    d->replay.cx = *cx;
    d->replay.at = 0u;
    d->replay.end = n;
    d->replay.active = 1;
    note(d, DEVICE_NOTE_REPLAY_STARTED, req->count, n);
    replay_pump(d, now_ms); /* as many items as the credit allows; the ready step sends the rest */
    return TPP_LINK_OK;
}

/* A reply item or a grant failed for the host: the call is ended with that status, and the state is free. */
static void on_replay_failed(void *user, const thermo_link_call_ctx *cx, int32_t status, uint64_t now_ms) {
    device *d = (device *)user;
    (void)thermo_link_fail_replay_readings(cx, status == 0 ? TPP_LINK_STATUS_INTERNAL : status, now_ms);
    d->replay.active = 0;
    note(d, DEVICE_NOTE_REPLAY_ENDED, status, 0);
}

/* The call ended without the device (cancelled, deadline passed, session lost): free the state, or every later request is BUSY. */
static void on_replay_ended(void *user, const thermo_link_call_ctx *cx, int32_t status, uint64_t now_ms) {
    device *d = (device *)user;
    (void)cx;
    (void)now_ms;
    d->replay.active = 0;
    note(d, DEVICE_NOTE_REPLAY_ENDED, status, 0);
}

/* The host has room again after a send that found none: goes on with the replay. */
static void on_replay_ready(void *user, const thermo_link_call_ctx *cx, uint64_t now_ms) {
    device *d = (device *)user;
    (void)cx;
    if (d->replay.active) {
        replay_pump(d, now_ms);
    }
}

static const thermo_link_replay_readings_steps g_steps = {
    .start = on_replay_start, .failed = on_replay_failed, .ended = on_replay_ended, .ready = on_replay_ready};

/** Sets the device up with cfg and fills link_cfg for the factory; INVALID_ARGUMENT when a hook is missing. */
int32_t device_setup(device *d, const device_config *cfg, tpp_link_config *link_cfg) {
    int32_t rc;
    if (d == NULL || cfg == NULL || link_cfg == NULL || cfg->now_ms == NULL || cfg->temperature == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    memset(d, 0, sizeof *d);
    d->cfg = *cfg;
    d->interval_ms = DEVICE_DEFAULT_INTERVAL_MS;
    d->started_ms = now_of(d);
    *link_cfg =
        (tpp_link_config){TPP_LINK_HEAD(tpp_link_config),        .max_packet = DEVICE_UNIT, .mtu = DEVICE_UNIT,      .channels = LINK_TABLE_CHANNELS_NEEDED,
                          .max_message = LINK_TABLE_MAX_MESSAGE, .rx_slots = SLOTS_RX_TX,   .tx_slots = SLOTS_RX_TX, .max_calls = MAX_CALLS,
                          .stream_window = STREAM_WINDOW};
    if (cfg->on_event != NULL) { /* before fill: the hub is frozen after it */
        rc = tpp_link_hub_on_event(&d->hub, cfg->on_event, cfg->user);
        if (rc != TPP_LINK_OK) {
            return rc;
        }
    }
    rc = thermo_link_attach(&d->hub, &d->svc);
    return rc != TPP_LINK_OK ? rc : tpp_link_hub_fill(&d->hub, link_cfg);
}

/** Serves the methods of the device on the link of conn. */
int32_t device_start(device *d, tpp_link_conn *conn) {
    int32_t rc = thermo_link_use(&d->svc, tpp_link_conn_link(conn), &g_codecs);
    if (rc != TPP_LINK_OK) {
        return rc;
    }
    d->conn = conn;
    rc = thermo_link_serve_configure_reporting(&d->svc, on_configure, d);
    return rc != TPP_LINK_OK ? rc : thermo_link_serve_replay_readings(&d->svc, &g_steps, d);
}

/* Takes a reading when one is due: into the ring, and marked to be published when the session is open. */
static void sample(device *d, uint64_t now) {
    acme_thermo_v1_Reading *r;
    if (now < d->next_ms) {
        return;
    }
    r = &d->ring[d->total % DEVICE_RING];
    r->centi_celsius = d->cfg.temperature(d->cfg.user);
    r->has_uptime = true;
    r->uptime = duration_of_ms(now - d->started_ms);
    d->total++;
    d->next_ms = now + d->interval_ms;
    d->unsent = tpp_link_get_state(tpp_link_conn_link(d->conn)) == TPP_LINK_STATE_OPEN;
}

/* Publishes the newest reading; WOULD_BLOCK keeps it for the next turn, any other refusal drops it (a reading is not worth a queue). */
static void publish(device *d, uint64_t now) {
    acme_thermo_v1_PublishReadingRequest pr;
    int32_t rc;
    if (!d->unsent) {
        return;
    }
    pr.has_reading = true;
    pr.reading = d->ring[(d->total - 1u) % DEVICE_RING];
    rc = thermo_link_publish_reading(&d->svc, &pr, now);
    if (rc == TPP_LINK_E_WOULD_BLOCK) {
        return;
    }
    d->unsent = 0;
    if (rc == TPP_LINK_OK) {
        note(d, DEVICE_NOTE_PUBLISHED, (int64_t)d->total - 1, pr.reading.centi_celsius);
    }
}

/* Sends the items of the replay until the host has no room (WOULD_BLOCK: the ready step goes on), then ends the call with OK. NOT_FOUND from either is the end of the call. */
static void replay_pump(device *d, uint64_t now) {
    int32_t rc = TPP_LINK_OK;
    while (d->replay.at < d->replay.end) {
        acme_thermo_v1_ReplayReadingsResponse item;
        item.has_reading = true;
        item.reading = d->replay.items[d->replay.at];
        rc = thermo_link_send_replay_readings(&d->replay.cx, &item, now);
        if (rc != TPP_LINK_OK) {
            break;
        }
        d->replay.at++;
    }
    if (rc == TPP_LINK_OK) {
        rc = thermo_link_finish_replay_readings(&d->replay.cx, now);
    }
    if (rc == TPP_LINK_OK) {
        note(d, DEVICE_NOTE_REPLAY_FINISHED, d->replay.end, 0);
    }
    if (rc == TPP_LINK_E_WOULD_BLOCK || rc == TPP_LINK_E_BUSY) {
        return;
    }
    if (rc != TPP_LINK_OK && rc != TPP_LINK_E_NOT_FOUND) {
        (void)thermo_link_fail_replay_readings(&d->replay.cx, TPP_LINK_STATUS_INTERNAL, now);
    }
    d->replay.active = 0;
}

/** One turn: steps the link, takes and publishes a reading when one is due, and writes the time to come back in wake_ms. */
int32_t device_turn(device *d, uint64_t *wake_ms) {
    uint64_t next = 0u, now, wake;
    int32_t rc;
    do {
        now = now_of(d);
        rc = tpp_link_conn_step(d->conn, now, &next);
        if (rc != TPP_LINK_OK) { /* a transport that is not ready (a nonce that has no entropy yet): come back soon */
            *wake_ms = now + (uint64_t)CALL_SLACK_MS * 5u;
            return rc;
        }
    } while (tpp_link_hub_poll(&d->hub, now_of(d)) != 0);
    now = now_of(d);
    sample(d, now);
    publish(d, now);
    rc = tpp_link_conn_step(d->conn, now_of(d), &next);
    wake = next < d->next_ms ? next : d->next_ms;
    if (d->unsent && wake > now + CALL_SLACK_MS) {
        wake = now + CALL_SLACK_MS;
    }
    *wake_ms = wake;
    return rc;
}
