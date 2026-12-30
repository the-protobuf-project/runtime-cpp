// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/onelink/thermo.c The device side of the Thermometer (thermo.h): the
 * handlers of the generated service of the role device, over the codecs of
 * thermo_codecs.h. @ingroup updates_onelink */
#include "thermo.h"

#include <string.h>

#include "acme/thermo/v1/Thermometer.service.h"
#include "thermo_codecs.h"

/** The shortest interval of ConfigureReporting that is answered as asked. */
#define MIN_INTERVAL_MS 100u
/** The longest interval of ConfigureReporting that is answered as asked. */
#define MAX_INTERVAL_MS 60000u

/** The Thermometer of the device: the generated service, the gate and the state of the
 * open replay. */
struct thermo {
    /// the generated service object
    thermo_link svc;
    /// NULL, or the hold of a replay
    thermo_gate gate;
    /// given to the gate
    void *gate_user;
    /// the open replay
    thermo_link_call_ctx cx;
    /** @{ */ uint32_t active, count, at;
    /**< a replay is open; the items asked for; the items sent */ /** @} */
    /** @{ */ uint32_t published, replays, items;
    /**< readings published; replays that ended with OK; items sent in all */ /** @}
                                                                               */
};

uint32_t thermo_gate_update(void *user, uint32_t count) {
    thermo_update_gate *g = (thermo_update_gate *)user;
    tpp_updates_status st;
    uint64_t allowed;
    memset(&st, 0, sizeof st);
    st.struct_size = (uint32_t)sizeof st, st.abi_version = TPP_UPDATES_ABI_VERSION;
    if (tpp_updates_status_get(g->core, &st) != TPP_UPDATES_OK) {
        return 0u;
    }
    if (st.state == TPP_UPDATES_STATE_DOWNLOADING && st.size != 0u) {
        g->started = 1u;
    } else {
        return g->started ? count : 0u;
    }
    allowed = (uint64_t)st.offset * (count + 1u) / st.size;
    return allowed > count ? count : (uint32_t)allowed;
}

uint32_t thermo_size(void) {
    return (uint32_t)((sizeof(thermo) + 7u) & ~(size_t)7u);
}

/** The n-th reading of the replay: a temperature that rises by 0.01 degrees and an uptime
 * of n seconds. @param n the number of the reading @return the reading */
static acme_thermo_v1_Reading reading(uint32_t n) {
    acme_thermo_v1_Reading r;
    memset(&r, 0, sizeof r);
    r.centi_celsius = THERMO_BASE + (int32_t)n;
    r.has_uptime = true;
    r.uptime.seconds = (int64_t)n;
    return r;
}

/** ConfigureReporting: an interval from 100 ms to 60 s is answered as asked; any other,
 * or none, is INVALID_ARGUMENT without a response. @param user the Thermometer @param cx
 * the call @param req the request @param now_ms the clock @return TPP_LINK_OK, or
 * TPP_LINK_E_BUSY when the reply could not go out */
static int32_t on_configure(void *user, const thermo_link_call_ctx *cx,
                            const acme_thermo_v1_ConfigureReportingRequest *req,
                            uint64_t now_ms) {
    acme_thermo_v1_ConfigureReportingResponse rep;
    const google_protobuf_Duration *d = &req->interval;
    const uint64_t ns = d->seconds < 0 || d->nanos < 0
                            ? 0u
                            : (uint64_t)d->seconds * 1000000000u + (uint64_t)d->nanos;
    const int refused = !req->has_interval || d->seconds > 61 ||
                        ns < (uint64_t)MIN_INTERVAL_MS * 1000000u ||
                        ns > (uint64_t)MAX_INTERVAL_MS * 1000000u;
    (void)user;
    memset(&rep, 0, sizeof rep);
    rep.has_interval = !refused, rep.interval = req->interval;
    return thermo_link_reply_configure_reporting(
               cx, refused ? TPP_LINK_STATUS_INVALID_ARGUMENT : 0, &rep, now_ms) ==
                   TPP_LINK_OK
               ? TPP_LINK_OK
               : TPP_LINK_E_BUSY;
}

/** Sends the items that the gate allows; the call ends with OK after the last one.
 * WOULD_BLOCK waits for the ready step or the next turn. @param t the Thermometer
 * @param now the clock */
static void pump(thermo *t, uint64_t now) {
    uint32_t allowed;
    int32_t rc = TPP_LINK_OK;
    if (!t->active) {
        return;
    }
    allowed = t->gate != NULL ? t->gate(t->gate_user, t->count) : t->count;
    while (t->at < t->count && t->at < allowed) {
        acme_thermo_v1_ReplayReadingsResponse item;
        item.has_reading = true;
        item.reading = reading(THERMO_HELD - t->count + t->at);
        rc = thermo_link_send_replay_readings(&t->cx, &item, now);
        if (rc != TPP_LINK_OK) {
            break;
        }
        t->at++, t->items++;
    }
    if (t->at < t->count &&
        (rc == TPP_LINK_OK || rc == TPP_LINK_E_WOULD_BLOCK || rc == TPP_LINK_E_BUSY)) {
        return; /* held by the gate, or waiting for room */
    }
    if (t->at == t->count) {
        rc = thermo_link_finish_replay_readings(&t->cx, now);
        if (rc == TPP_LINK_OK) {
            t->replays++;
        }
        if (rc == TPP_LINK_E_WOULD_BLOCK || rc == TPP_LINK_E_BUSY) {
            return;
        }
    }
    t->active = 0u;
}

/** ReplayReadings starts: InvalidArgument for a count outside 1 to THERMO_HELD, Busy
 * while a replay runs, else the first readings go out. @param user the Thermometer
 * @param cx the call @param req the request @param now_ms the clock @return TPP_LINK_OK,
 * or TPP_LINK_E_BUSY to be called again */
static int32_t on_start(void *user, const thermo_link_call_ctx *cx,
                        const acme_thermo_v1_ReplayReadingsRequest *req,
                        uint64_t now_ms) {
    thermo *t = (thermo *)user;
    if (req->count < 1 || req->count > (int32_t)THERMO_HELD) {
        return thermo_link_fail_replay_readings(cx, TPP_LINK_STATUS_INVALID_ARGUMENT,
                                                now_ms) == TPP_LINK_OK
                   ? TPP_LINK_OK
                   : TPP_LINK_E_BUSY;
    }
    if (t->active) {
        return TPP_LINK_E_BUSY;
    }
    t->cx = *cx, t->count = (uint32_t)req->count, t->at = 0u, t->active = 1u;
    pump(t, now_ms);
    return TPP_LINK_OK;
}

/** ReplayReadings failed on the link: ends the call with its status (Internal for none)
 * and frees the replay. @param user the Thermometer @param cx the call @param status its
 * status @param now_ms the clock */
static void on_failed(void *user, const thermo_link_call_ctx *cx, int32_t status,
                      uint64_t now_ms) {
    (void)thermo_link_fail_replay_readings(
        cx, status == 0 ? TPP_LINK_STATUS_INTERNAL : status, now_ms);
    ((thermo *)user)->active = 0u;
}

/** ReplayReadings ended: frees the replay. @param user the Thermometer @param cx the call
 * @param status its status @param now_ms the clock */
static void on_ended(void *user, const thermo_link_call_ctx *cx, int32_t status,
                     uint64_t now_ms) {
    (void)cx, (void)status, (void)now_ms;
    ((thermo *)user)->active = 0u;
}

/** The stream has room again: sends the next readings. @param user the Thermometer
 * @param cx the call @param now_ms the clock */
static void on_ready(void *user, const thermo_link_call_ctx *cx, uint64_t now_ms) {
    (void)cx;
    pump((thermo *)user, now_ms);
}

/** The steps of ReplayReadings that the Thermometer serves. */
static const thermo_link_replay_readings_steps g_steps = {
    .start = on_start, .failed = on_failed, .ended = on_ended, .ready = on_ready};

int32_t thermo_attach(tpp_link_hub *hub, void *memory, uint32_t len, thermo_gate gate,
                      void *gate_user, thermo **out) {
    thermo *t = (thermo *)memory;
    int32_t rc;
    if (hub == NULL || memory == NULL || out == NULL || len < thermo_size() ||
        ((uintptr_t)memory & 7u) != 0u) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    memset(memory, 0, thermo_size());
    t->gate = gate, t->gate_user = gate_user;
    rc = thermo_link_attach(hub, &t->svc);
    if (rc == TPP_LINK_OK) {
        *out = t;
    }
    return rc;
}

int32_t thermo_use(thermo *t, tpp_link *link) {
    int32_t rc = thermo_link_use(&t->svc, link, &g_codecs);
    if (rc == TPP_LINK_OK) {
        rc = thermo_link_serve_configure_reporting(&t->svc, on_configure, t);
    }
    return rc != TPP_LINK_OK ? rc
                             : thermo_link_serve_replay_readings(&t->svc, &g_steps, t);
}

void thermo_turn(thermo *t, uint64_t now_ms) {
    pump(t, now_ms);
}

int32_t thermo_publish(thermo *t, uint64_t now_ms) {
    acme_thermo_v1_PublishReadingRequest m;
    m.has_reading = true;
    m.reading = reading(t->published % THERMO_HELD);
    const int32_t rc = thermo_link_publish_reading(&t->svc, &m, now_ms);
    if (rc == TPP_LINK_OK) {
        t->published++;
    }
    return rc;
}

void thermo_counts(const thermo *t, uint32_t *replays, uint32_t *items) {
    *replays = t->replays, *items = t->items;
}
