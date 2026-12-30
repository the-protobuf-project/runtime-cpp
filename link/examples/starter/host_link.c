// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/examples/starter/host_link.c The link of the host of the computer test:
 * setup, the handlers of the topic, of the calls and of the events, and the two calls the
 * phases make. @ingroup link_examples */
#include <inttypes.h>
#include <stdio.h>

#include "host.h"
#include "codecs.h" /* after host.h: it needs the generated header that host.h includes */
#include "duration.h"
#include "link.table.h"
#include "link/platforms/os/os.h"
#include "ramp.h"

/* 1 when v is the reading after prev on the ramp of the device. */
static int follows(int32_t prev, int32_t v) {
    return v == prev + 1 ||
           (prev == RAMP_BASE + (int32_t)RAMP_SPAN - 1 && v == RAMP_BASE);
}

/* The application's events, called by the hub after the service: the session. */
static void on_event(void *user, const tpp_link_event *e) {
    host *h = (host *)user;
    tpp_link_peer_info info = {TPP_LINK_HEAD(tpp_link_peer_info)};
    if (e->code == TPP_LINK_EV_OPEN &&
        tpp_link_get_peer_info(e->link, &info) == TPP_LINK_OK) {
        h->opened = 1;
        h->agreed = info.agreed_names;
        h->schemas_equal = info.schemas_equal;
        printf("host: session open: names agreed %" PRIu32 ", schemas equal %s\n",
               info.agreed_names, info.schemas_equal != 0u ? "true" : "false");
    } else if (e->code == TPP_LINK_EV_LOST) {
        h->lost = 1;
    }
}

/* The topic: a reading of the device. */
static int32_t on_reading(void *user, const acme_thermo_v1_PublishReadingRequest *m,
                          uint64_t now_ms) {
    host_readings *r = &((host *)user)->readings;
    (void)now_ms;
    int32_t v = m->reading.centi_celsius;
    if (r->count == 0u) {
        r->first = v;
        r->first_at = tpp_os_now_ms();
        r->ordered = 1;
    } else if (!follows(r->last, v)) {
        r->ordered = 0;
    }
    r->last = v;
    r->last_at = tpp_os_now_ms();
    r->at[r->count % 16u] = r->last_at;
    r->count++;
    return TPP_LINK_OK;
}

/** ConfigureReporting ended: keeps its status and the interval the device uses. */
static void on_configured(void *user, int32_t status,
                          const acme_thermo_v1_ConfigureReportingResponse *rep,
                          uint64_t now_ms) {
    host *h = (host *)user;
    (void)now_ms;
    h->cstatus = status;
    h->cinterval_ms = rep != NULL ? duration_ms(&rep->interval) : 0u;
    h->cstate = 2;
}

/* A reply item: taken when the consumer's pace allows, else BUSY (the device sends it
 * again); it must be the next reading of the ramp, with a later uptime. */
static int32_t on_item(void *user, uint32_t call_id,
                       const acme_thermo_v1_ReplayReadingsResponse *item, uint64_t now) {
    host_replay_state *r = &((host *)user)->rp;
    uint64_t up = duration_ms(&item->reading.uptime);
    int32_t v = item->reading.centi_celsius;
    (void)call_id;
    r->offered++;
    if (r->pace_ms == REFUSE_ALL || now < r->next_ok_ms) {
        return TPP_LINK_E_BUSY;
    }
    if (r->items == 0u) {
        r->first = v;
    } else if (!follows(r->last, v) || up <= r->uptime_ms) {
        r->ordered = 0;
    }
    r->last = v;
    r->uptime_ms = up;
    r->items++;
    r->next_ok_ms = now + r->pace_ms;
    return TPP_LINK_OK;
}

/** ReplayReadings ended: keeps its status. */
static void on_replayed(void *user, int32_t status, uint64_t now_ms) {
    host_replay_state *r = &((host *)user)->rp;
    (void)now_ms;
    r->status = status;
    r->state = 2;
}

/** Sets the host up and fills link_cfg for the factory. */
int32_t host_setup(host *h, tpp_link_config *link_cfg) {
    *link_cfg = (tpp_link_config){TPP_LINK_HEAD(tpp_link_config),
                                  .max_packet = 244,
                                  .mtu = 244,
                                  .channels = LINK_TABLE_CHANNELS_NEEDED,
                                  .max_message = LINK_TABLE_MAX_MESSAGE,
                                  .rx_slots = 2,
                                  .tx_slots = 2,
                                  .max_calls = 4,
                                  .stream_window = 2};
    if (tpp_link_hub_on_event(&h->hub, on_event, h) != TPP_LINK_OK ||
        thermo_link_attach(&h->hub, &h->svc) != TPP_LINK_OK) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    return tpp_link_hub_fill(&h->hub, link_cfg);
}

/** Uses the service on the link of the conn and listens to the readings. */
int32_t host_start(host *h) {
    int32_t rc = thermo_link_use(&h->svc, tpp_link_conn_link(&h->conn), &g_codecs);
    return rc != TPP_LINK_OK ? rc
                             : thermo_link_on_publish_reading(&h->svc, on_reading, h);
}

/** Asks the device for an interval of ms. */
int host_configure(host *h, uint32_t ms, uint64_t now) {
    return host_configure_raw(h, 1, duration_of_ms(ms), now);
}

/** Calls ConfigureReporting with this interval (none when has_interval is 0), once per
 * configuration; the state of the call. */
int host_configure_raw(host *h, int has_interval, google_protobuf_Duration interval,
                       uint64_t now) {
    acme_thermo_v1_ConfigureReportingRequest req;
    if (h->cstate == 0) { /* WOULD_BLOCK or the like: asked again next turn */
        req.has_interval = has_interval != 0;
        req.interval = interval;
        if (thermo_link_configure_reporting(&h->svc, &req, on_configured, h, 0u, NULL,
                                            now) == TPP_LINK_OK) {
            h->cstate =
                1; /* the default deadline of the method; the call id is not wanted */
        }
        return PHASE_RUN;
    }
    if (h->cstate != 2) {
        return PHASE_RUN;
    }
    h->cstate = 0;
    return PHASE_DONE;
}

/** Calls ReplayReadings for count readings, taking one item every pace_ms; the state of
 * the call. */
int host_replay(host *h, int32_t count, uint32_t pace_ms, uint32_t deadline_ms,
                uint64_t now) {
    acme_thermo_v1_ReplayReadingsRequest req;
    if (h->rp.state == 0) {
        h->rp = (host_replay_state){.count = count, .pace_ms = pace_ms, .ordered = 1};
        req.count = count;
        if (thermo_link_replay_readings(&h->svc, &req, on_item, on_replayed, h,
                                        deadline_ms, &h->rp.call_id,
                                        now) == TPP_LINK_OK) {
            h->rp.state = 1;
        }
        return PHASE_RUN;
    }
    if (h->rp.state != 2) {
        return PHASE_RUN;
    }
    h->rp.state = 0;
    h->cancelled = 0;
    return PHASE_DONE;
}

/** Cancels the replay in flight. */
int32_t host_cancel(host *h, uint64_t now) {
    h->cancelled = 1;
    return thermo_link_cancel_replay_readings(&h->svc, h->rp.call_id, now);
}
