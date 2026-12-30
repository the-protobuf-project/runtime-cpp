// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/examples/starter/host_phases.c The phases of the host of the computer test (host.h): each one is a function that is called every turn until it says it is done. A phase asks the device for
   something and checks the answer; the lines it prints are the transcript of the test ("host: ..."). @ingroup link_examples */
#include <inttypes.h>
#include <stdio.h>

#include "host.h"
#include "link.table.h"
#include "link/platforms/os/os.h"

#define TIMEOUT_MS 10000u
#define SHORT_DEADLINE_MS \
    1500u             /* the deadline that the deadline phase gives the call: far shorter than THERMO_LINK_REPLAY_READINGS_DEFAULT_DEADLINE_MS (10 s) */
#define SLOW_MS 150u  /* the consumer of the first replay: slower than the device sends */
#define STUCK_MS 500u /* the consumer of the replay that runs into its deadline: takes an item every 0.5 s, so that no item is refused nine times */
#define READINGS_BEFORE_REPLAY 15u

/* Fails the phase with a reason. */
#define FAILF(h, ...) ((void)snprintf((h)->why, sizeof(h)->why, __VA_ARGS__), PHASE_FAIL)

/* The phase runs too long. */
static int late(const host *h, uint64_t now, uint64_t limit) {
    return now - h->phase_at > limit;
}

/** Phase 1: the session opens in time, with every name agreed and the schemas equal. */
static int phase_open(host *h, uint64_t now) {
    if (!h->opened) {
        return late(h, now, TIMEOUT_MS) ? FAILF(h, "no session within %u ms", TIMEOUT_MS) : PHASE_RUN;
    }
    return h->agreed == LINK_TABLE_N && h->schemas_equal ? PHASE_DONE
                                                         : FAILF(h, "names agreed %u, schemas equal %u", (unsigned)h->agreed, (unsigned)h->schemas_equal);
}

/** Phase 2: at least three readings arrive in time, in the order of the ramp. */
static int phase_readings(host *h, uint64_t now) {
    const host_readings *r = &h->readings;
    if (r->count < 3u) {
        return late(h, now, TIMEOUT_MS) ? FAILF(h, "%u readings in %u ms", (unsigned)r->count, TIMEOUT_MS) : PHASE_RUN;
    }
    if (!r->ordered) {
        return FAILF(h, "the readings are not in the order of the ramp");
    }
    printf("host: PublishReading: %u readings, %d to %d in order\n", (unsigned)r->count, (int)r->first, (int)r->last);
    return PHASE_DONE;
}

/* ConfigureReporting 100 ms, then the interval that the readings really have. */
static int phase_configure(host *h, uint64_t now) {
    const host_readings *r = &h->readings;
    uint32_t c0 = (uint32_t)h->mark;
    if (h->step == 0) {
        if (host_configure(h, HOST_MIN_INTERVAL_MS, now) != PHASE_DONE) {
            return late(h, now, TIMEOUT_MS) ? FAILF(h, "no answer to ConfigureReporting") : PHASE_RUN;
        }
        if (h->cstatus != 0 || h->cinterval_ms != HOST_MIN_INTERVAL_MS) {
            return FAILF(h, "ConfigureReporting 100 ms: status %d, interval %u", (int)h->cstatus, (unsigned)h->cinterval_ms);
        }
        printf("host: ConfigureReporting: asked 100 ms, answered %u ms, status 0\n", (unsigned)h->cinterval_ms);
        h->mark = r->count;
        h->step = 1;
        return PHASE_RUN;
    }
    if (r->count < c0 + 6u) {
        return late(h, now, TIMEOUT_MS) ? FAILF(h, "readings did not speed up") : PHASE_RUN;
    }
    uint64_t gap = (r->at[(c0 + 5u) % 16u] - r->at[(c0 + 1u) % 16u]) / 4u; /* the first reading after the answer, and the one four later */
    if (gap < 50u || gap > 250u) {
        return FAILF(h, "readings every %u ms after asking 100 ms", (unsigned)gap);
    }
    printf("host: ConfigureReporting: readings now arrive every %u ms (was 500 ms)\n", (unsigned)gap);
    return PHASE_DONE;
}

/* An interval shorter than the least and one longer than the most are both refused with INVALID_ARGUMENT and no response. */
static int phase_configure_edges(host *h, uint64_t now) {
    uint32_t ask = h->step == 0 ? 50u : 61000u;
    if (host_configure(h, ask, now) != PHASE_DONE) {
        return late(h, now, TIMEOUT_MS) ? FAILF(h, "no answer to ConfigureReporting") : PHASE_RUN;
    }
    if (h->cstatus != TPP_LINK_STATUS_INVALID_ARGUMENT || h->cinterval_ms != 0u) {
        return FAILF(h, "%u ms: status %d, interval %u", (unsigned)ask, (int)h->cstatus, (unsigned)h->cinterval_ms);
    }
    printf("host: ConfigureReporting: asked %u ms, status %d, answered %u ms\n", (unsigned)ask, (int)h->cstatus, (unsigned)h->cinterval_ms);
    return h->step++ == 0 ? PHASE_RUN : PHASE_DONE;
}

/* The ring in order, with a consumer slower than the device: the device waits for credit. */
static int phase_replay(host *h, uint64_t now) {
    const host_replay_state *p = &h->rp;
    if (h->step == 0) {
        if (h->readings.count < READINGS_BEFORE_REPLAY) {
            return late(h, now, TIMEOUT_MS) ? FAILF(h, "the ring has no %u readings", READINGS_BEFORE_REPLAY) : PHASE_RUN;
        }
        h->mark = (uint64_t)(int64_t)h->readings.last;
        h->step = 1;
    }
    if (host_replay(h, 10, SLOW_MS, 0u, now) != PHASE_DONE) {
        return late(h, now, TIMEOUT_MS) ? FAILF(h, "the replay did not end: %u items", (unsigned)p->items) : PHASE_RUN;
    }
    if (p->status != 0 || p->items != 10u || !p->ordered) {
        return FAILF(h, "replay of 10: status %d, %u items, ordered %d", (int)p->status, (unsigned)p->items, p->ordered);
    }
    if (p->last < (int32_t)h->mark || p->last > (int32_t)h->mark + 3 || p->last - p->first != 9) {
        return FAILF(h, "replay of 10: %d to %d, the last reading was %d", (int)p->first, (int)p->last, (int)h->mark);
    }
    printf("host: ReplayReadings: 10 items in order, %d to %d, consumer slower than the device (%u ms an item), status 0\n", (int)p->first, (int)p->last,
           SLOW_MS);
    return PHASE_DONE;
}

/* A count outside 1..60 is refused with INVALID_ARGUMENT and no item. */
static int phase_refused(host *h, uint64_t now) {
    static const int32_t counts[2] = {61, 0};
    if (host_replay(h, counts[h->step], 0u, 0u, now) != PHASE_DONE) {
        return late(h, now, TIMEOUT_MS) ? FAILF(h, "no answer to a replay of %d", (int)counts[h->step]) : PHASE_RUN;
    }
    if (h->rp.status != TPP_LINK_STATUS_INVALID_ARGUMENT || h->rp.items != 0u) {
        return FAILF(h, "replay of %d: status %d, %u items", (int)counts[h->step], (int)h->rp.status, (unsigned)h->rp.items);
    }
    printf("host: ReplayReadings: count %d refused, status %d (INVALID_ARGUMENT), 0 items\n", (int)counts[h->step], (int)h->rp.status);
    return h->step++ == 0 ? PHASE_RUN : PHASE_DONE;
}

/* Cancels a replay that is running, then replays again: it works only when the ended step of the device freed its state. */
static int phase_cancel(host *h, uint64_t now) {
    const host_replay_state *p = &h->rp;
    if (h->step == 0) {
        if (p->state == 1 && p->offered > 0u && !h->cancelled) {
            (void)host_cancel(h, now);
        }
        if (host_replay(h, 60, REFUSE_ALL, 0u, now) != PHASE_DONE) {
            return late(h, now, TIMEOUT_MS) ? FAILF(h, "the replay was not offered an item") : PHASE_RUN;
        }
        if (p->status != TPP_LINK_STATUS_CANCELLED) {
            return FAILF(h, "cancelled replay: status %d", (int)p->status);
        }
        printf("host: ReplayReadings: cancelled after the device offered an item, status %d (CANCELLED)\n", (int)p->status);
        h->step = 1;
        return PHASE_RUN;
    }
    if (host_replay(h, 5, 0u, 0u, now) != PHASE_DONE) {
        return late(h, now, TIMEOUT_MS) ? FAILF(h, "the replay after the cancel did not end: the device kept its state") : PHASE_RUN;
    }
    if (p->status != 0 || p->items != 5u || !p->ordered) {
        return FAILF(h, "replay after the cancel: status %d, %u items", (int)p->status, (unsigned)p->items);
    }
    printf("host: ReplayReadings: after the cancel, 5 items in order, %d to %d, status 0\n", (int)p->first, (int)p->last);
    return PHASE_DONE;
}

/* A replay that cannot end by itself runs into the deadline that the host gave the call (1.5 s, both sides: the argument of the call, not the 10 s of the method), then another one works. */
static int phase_deadline(host *h, uint64_t now) {
    const host_replay_state *p = &h->rp;
    if (h->step == 0) {
        if (p->state == 0 && h->mark == 0u) {
            h->mark = now;
        }
        if (host_replay(h, 60, STUCK_MS, SHORT_DEADLINE_MS, now) != PHASE_DONE) {
            return late(h, now, (uint64_t)2u * SHORT_DEADLINE_MS) ? FAILF(h, "the replay outlived its deadline") : PHASE_RUN;
        }
        if (p->status != TPP_LINK_STATUS_DEADLINE_EXCEEDED || now - h->mark < SHORT_DEADLINE_MS - 100u || now - h->mark > SHORT_DEADLINE_MS + 1000u) {
            return FAILF(h, "deadline replay: status %d after %u ms", (int)p->status, (unsigned)(now - h->mark));
        }
        printf("host: ReplayReadings: deadline passed after %u ms, status %d (DEADLINE_EXCEEDED), %u items taken\n", (unsigned)(now - h->mark), (int)p->status,
               (unsigned)p->items);
        h->step = 1;
        return PHASE_RUN;
    }
    if (host_replay(h, 3, 0u, 0u, now) != PHASE_DONE) {
        return late(h, now, 2u * SHORT_DEADLINE_MS + TIMEOUT_MS) ? FAILF(h, "the replay after the deadline did not end: the device kept its state") : PHASE_RUN;
    }
    if (p->status != 0 || p->items != 3u || !p->ordered) {
        return FAILF(h, "replay after the deadline: status %d, %u items", (int)p->status, (unsigned)p->items);
    }
    printf("host: ReplayReadings: after the deadline, 3 items in order, %d to %d, status 0\n", (int)p->first, (int)p->last);
    return PHASE_DONE;
}

/** One turn of the current phase; PHASE_DONE after the last. */
int host_phase(host *h, uint64_t now) {
    static int (*const phases[HOST_PHASES])(host *, uint64_t) = {phase_open,   phase_readings, phase_configure, phase_configure_edges,
                                                                 phase_replay, phase_refused,  phase_cancel,    phase_deadline};
    const int total = h->bounds ? 2 : HOST_PHASES; /* the case bounds: the session, then its twelve steps */
    int rc;
    if (h->phase >= total) {
        return PHASE_DONE;
    }
    if (h->phase_at == 0u) {
        h->phase_at = now;
    }
    rc = h->bounds ? (h->phase == 0 ? phase_open(h, now) : host_bounds_phase(h, now)) : phases[h->phase](h, now);
    if (rc == PHASE_DONE) {
        h->phase++;
        h->step = 0;
        h->mark = 0u;
        h->phase_at = now;
        return h->phase >= total ? PHASE_DONE : PHASE_RUN;
    }
    return rc;
}
