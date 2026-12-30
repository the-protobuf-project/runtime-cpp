// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/examples/starter/host_phases.c The phases of the host of the computer test
   (host.h): each one is a function that is called every turn until it says it is done. A
   phase asks the device for something and checks the answer; the lines it prints are the
   transcript of the test ("host: ..."). This file has the session, the readings and
   ConfigureReporting; the phases of ReplayReadings are in host_replays.c.
   @ingroup link_examples */
#include <inttypes.h>
#include <stdio.h>

#include "host.h"
#include "link.table.h"
#include "link/platforms/os/os.h"

/** Phase 1: the session opens in time, with every name agreed and the schemas equal. */
static int phase_open(host *h, uint64_t now) {
    if (!h->opened) {
        return host_late(h, now, HOST_TIMEOUT_MS)
                   ? HOST_FAILF(h, "no session within %u ms", HOST_TIMEOUT_MS)
                   : PHASE_RUN;
    }
    return h->agreed == LINK_TABLE_N && h->schemas_equal
               ? PHASE_DONE
               : HOST_FAILF(h, "names agreed %u, schemas equal %u", (unsigned)h->agreed,
                            (unsigned)h->schemas_equal);
}

/** Phase 2: at least three readings arrive in time, in the order of the ramp. */
static int phase_readings(host *h, uint64_t now) {
    const host_readings *r = &h->readings;
    if (r->count < 3u) {
        return host_late(h, now, HOST_TIMEOUT_MS)
                   ? HOST_FAILF(h, "%u readings in %u ms", (unsigned)r->count,
                                HOST_TIMEOUT_MS)
                   : PHASE_RUN;
    }
    if (!r->ordered) {
        return HOST_FAILF(h, "the readings are not in the order of the ramp");
    }
    printf("host: PublishReading: %u readings, %d to %d in order\n", (unsigned)r->count,
           (int)r->first, (int)r->last);
    return PHASE_DONE;
}

/* ConfigureReporting 100 ms, then the interval that the readings really have. */
static int phase_configure(host *h, uint64_t now) {
    const host_readings *r = &h->readings;
    uint32_t c0 = (uint32_t)h->mark;
    if (h->step == 0) {
        if (host_configure(h, HOST_MIN_INTERVAL_MS, now) != PHASE_DONE) {
            return host_late(h, now, HOST_TIMEOUT_MS)
                       ? HOST_FAILF(h, "no answer to ConfigureReporting")
                       : PHASE_RUN;
        }
        if (h->cstatus != 0 || h->cinterval_ms != HOST_MIN_INTERVAL_MS) {
            return HOST_FAILF(h, "ConfigureReporting 100 ms: status %d, interval %u",
                              (int)h->cstatus, (unsigned)h->cinterval_ms);
        }
        printf("host: ConfigureReporting: asked 100 ms, answered %u ms, status 0\n",
               (unsigned)h->cinterval_ms);
        h->mark = r->count;
        h->step = 1;
        return PHASE_RUN;
    }
    if (r->count < c0 + 6u) {
        return host_late(h, now, HOST_TIMEOUT_MS)
                   ? HOST_FAILF(h, "readings did not speed up")
                   : PHASE_RUN;
    }
    uint64_t gap = (r->at[(c0 + 5u) % 16u] - r->at[(c0 + 1u) % 16u]) /
                   4u; /* the first reading after the answer, and the one four later */
    if (gap < 50u || gap > 250u) {
        return HOST_FAILF(h, "readings every %u ms after asking 100 ms", (unsigned)gap);
    }
    printf("host: ConfigureReporting: readings now arrive every %u ms (was 500 ms)\n",
           (unsigned)gap);
    return PHASE_DONE;
}

/* An interval shorter than the least and one longer than the most are both refused with
 * INVALID_ARGUMENT and no response. */
static int phase_configure_edges(host *h, uint64_t now) {
    uint32_t ask = h->step == 0 ? 50u : 61000u;
    if (host_configure(h, ask, now) != PHASE_DONE) {
        return host_late(h, now, HOST_TIMEOUT_MS)
                   ? HOST_FAILF(h, "no answer to ConfigureReporting")
                   : PHASE_RUN;
    }
    if (h->cstatus != TPP_LINK_STATUS_INVALID_ARGUMENT || h->cinterval_ms != 0u) {
        return HOST_FAILF(h, "%u ms: status %d, interval %u", (unsigned)ask,
                          (int)h->cstatus, (unsigned)h->cinterval_ms);
    }
    printf("host: ConfigureReporting: asked %u ms, status %d, answered %u ms\n",
           (unsigned)ask, (int)h->cstatus, (unsigned)h->cinterval_ms);
    return h->step++ == 0 ? PHASE_RUN : PHASE_DONE;
}

/** One turn of the current phase; PHASE_DONE after the last. */
int host_phase(host *h, uint64_t now) {
    static int (*const phases[HOST_PHASES])(host *, uint64_t) = {
        phase_open,        phase_readings,     phase_configure,   phase_configure_edges,
        host_phase_replay, host_phase_refused, host_phase_cancel, host_phase_deadline};
    const int total =
        h->bounds ? 2
                  : HOST_PHASES; /* the case bounds: the session, then its twelve steps */
    int rc;
    if (h->phase >= total) {
        return PHASE_DONE;
    }
    if (h->phase_at == 0u) {
        h->phase_at = now;
    }
    rc = h->bounds ? (h->phase == 0 ? phase_open(h, now) : host_bounds_phase(h, now))
                   : phases[h->phase](h, now);
    if (rc == PHASE_DONE) {
        h->phase++;
        h->step = 0;
        h->mark = 0u;
        h->phase_at = now;
        return h->phase >= total ? PHASE_DONE : PHASE_RUN;
    }
    return rc;
}
