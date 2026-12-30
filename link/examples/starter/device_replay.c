// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/examples/starter/device_replay.c The ReplayReadings member of the device of
   device.h: its four steps and the pump that sends the readings. The replay is sent from
   its start step and from its ready step, which the service runs after a send that found
   no room: no turn retries it. device.c serves the steps (device_replay.h).
   @ingroup link_examples */
#include "device_replay.h"

/* ReplayReadings, start: the count must be 1..60; one replay at a time (BUSY: the host
 * sends the request again). The readings are copied, oldest first. */
static void replay_pump(device *d, uint64_t now);
/** ReplayReadings starts: InvalidArgument for a count outside 1 to DEVICE_RING; otherwise
 * the newest readings, at most as many as are held, go out. */
static int32_t on_replay_start(void *user, const thermo_link_call_ctx *cx,
                               const acme_thermo_v1_ReplayReadingsRequest *req,
                               uint64_t now_ms) {
    device *d = (device *)user;
    uint32_t held = d->total < DEVICE_RING ? d->total : DEVICE_RING, n;
    if (req->count < 1 ||
        req->count > (int32_t)DEVICE_RING) { /* the proto says 1..60: refused from inside
                                                the start step */
        if (thermo_link_fail_replay_readings(cx, TPP_LINK_STATUS_INVALID_ARGUMENT,
                                             now_ms) != TPP_LINK_OK) {
            return TPP_LINK_E_BUSY;
        }
        device_say(d, DEVICE_NOTE_REPLAY_REFUSED, req->count, 0);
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
    device_say(d, DEVICE_NOTE_REPLAY_STARTED, req->count, n);
    replay_pump(
        d,
        now_ms); /* as many items as the credit allows; the ready step sends the rest */
    return TPP_LINK_OK;
}

/* A reply item or a grant failed for the host: the call is ended with that status, and
 * the state is free. */
static void on_replay_failed(void *user, const thermo_link_call_ctx *cx, int32_t status,
                             uint64_t now_ms) {
    device *d = (device *)user;
    (void)thermo_link_fail_replay_readings(
        cx, status == 0 ? TPP_LINK_STATUS_INTERNAL : status, now_ms);
    d->replay.active = 0;
    device_say(d, DEVICE_NOTE_REPLAY_ENDED, status, 0);
}

/* The call ended without the device (cancelled, deadline passed, session lost): free the
 * state, or every later request is BUSY. */
static void on_replay_ended(void *user, const thermo_link_call_ctx *cx, int32_t status,
                            uint64_t now_ms) {
    device *d = (device *)user;
    (void)cx;
    (void)now_ms;
    d->replay.active = 0;
    device_say(d, DEVICE_NOTE_REPLAY_ENDED, status, 0);
}

/* The host has room again after a send that found none: goes on with the replay. */
static void on_replay_ready(void *user, const thermo_link_call_ctx *cx, uint64_t now_ms) {
    device *d = (device *)user;
    (void)cx;
    if (d->replay.active) {
        replay_pump(d, now_ms);
    }
}

const thermo_link_replay_readings_steps device_replay_steps = {.start = on_replay_start,
                                                               .failed = on_replay_failed,
                                                               .ended = on_replay_ended,
                                                               .ready = on_replay_ready};

/* Sends the items of the replay until the host has no room (WOULD_BLOCK: the ready step
 * goes on), then ends the call with OK. NOT_FOUND from either is the end of the call. */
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
        device_say(d, DEVICE_NOTE_REPLAY_FINISHED, d->replay.end, 0);
    }
    if (rc == TPP_LINK_E_WOULD_BLOCK || rc == TPP_LINK_E_BUSY) {
        return;
    }
    if (rc != TPP_LINK_OK && rc != TPP_LINK_E_NOT_FOUND) {
        (void)thermo_link_fail_replay_readings(&d->replay.cx, TPP_LINK_STATUS_INTERNAL,
                                               now);
    }
    d->replay.active = 0;
}
