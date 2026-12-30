// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/examples/starter/host_bounds.c The case bounds of the starter README, for
   the host in C: twelve steps over the limits of the contract of the Thermometer (an
   interval of 100 ms to 60 s, a count of 1 to 60) and the values just outside them. Each
   step asks the device, checks the answer and prints "host: bounds N: ok"; the last
   prints "host: bounds passed" in host_test.c. A step that does not get its answer fails
   the phase with the reason; host_test.c names the step. The state is in struct host
   (step, sub, since, base, at3). @ingroup link_examples */
#include <inttypes.h>
#include <stdio.h>

#include "duration.h"
#include "host.h"

#define STEP_MS 10000u       /* the longest a step may take */
#define FAST_WINDOW_MS 1000u /* step 7: three readings within a second */
#define RING 60u

#define FAILB(h, ...) ((void)snprintf((h)->why, sizeof(h)->why, __VA_ARGS__), PHASE_FAIL)

/* What the device must answer to one ask. */
typedef struct ask {
    int has;         /* the request holds an interval */
    int64_t seconds; /* its Duration */
    int32_t nanos;
    int ok; /* 1: OK and the same interval; 0: INVALID_ARGUMENT and no response */
} ask;

/* Steps 1 to 6: 1 s, 60 s, 100 ms; 99 ms, 60 s and 1 ms; none, then -1 s. */
static const ask g_asks[7] = {
    {1, 1, 0, 1},        {1, 60, 0, 1}, {1, 0, 100000000, 1}, {1, 0, 99000000, 0},
    {1, 60, 1000000, 0}, {0, 0, 0, 0},  {1, -1, 0, 0}};

/* ConfigureReporting of steps 1 to 6 (the ask a, or the second of step 6): PHASE_DONE
 * when the answer was the right one. */
static int configure_step(host *h, const ask *a, uint64_t now) {
    google_protobuf_Duration iv;
    iv.seconds = a->seconds;
    iv.nanos = a->nanos;
    if (host_configure_raw(h, a->has, iv, now) != PHASE_DONE) {
        return now - h->since > STEP_MS ? FAILB(h, "no answer to ConfigureReporting")
                                        : PHASE_RUN;
    }
    if (a->ok && (h->cstatus != 0 || h->cinterval_ms != duration_ms(&iv))) {
        return FAILB(h, "%" PRIu64 " ms: status %d, answered %u ms", duration_ms(&iv),
                     (int)h->cstatus, (unsigned)h->cinterval_ms);
    }
    if (!a->ok &&
        (h->cstatus != TPP_LINK_STATUS_INVALID_ARGUMENT || h->cinterval_ms != 0u)) {
        return FAILB(h,
                     "refused ask (%d s %d ns): status %d, answered %u ms, wanted "
                     "INVALID_ARGUMENT and no response",
                     (int)a->seconds, (int)a->nanos, (int)h->cstatus,
                     (unsigned)h->cinterval_ms);
    }
    return PHASE_DONE;
}

/* Steps 7 and 8: readings. Step 7: three within a second (the refusals changed nothing,
 * the interval in use is still 100 ms); step 8: 60 since step 3 (the ring is full). */
static int readings_step(host *h, uint64_t now) {
    uint64_t n = h->readings.count;
    if (h->step == 6) {
        if (h->sub == 0) {
            h->base = n;
            h->sub = 1;
        }
        if (n >= h->base + 3u) {
            return PHASE_DONE;
        }
        return now - h->since > FAST_WINDOW_MS
                   ? FAILB(h, "%u readings in 1 s, the interval in use is not 100 ms",
                           (unsigned)(n - h->base))
                   : PHASE_RUN;
    }
    if (n >= h->at3 + RING) {
        return PHASE_DONE;
    }
    return now - h->since > STEP_MS
               ? FAILB(h, "%u readings since step 3 in 10 s", (unsigned)(n - h->at3))
               : PHASE_RUN;
}

/* Steps 9 to 12: a replay of count must end with status and items; {0, 61} (step 11) is
   two of them. The table of the README has -1 as a third, which this host cannot send:
   the generated request is sized for the bounds of the proto
   (THERMO_LINK_REPLAY_READINGS_REQUEST_MAX_SIZE is 2 bytes, a count of -1 is ten), so its
   encoder refuses it. */
static int replay_step(host *h, int32_t count, int32_t status, uint32_t items,
                       uint64_t now) {
    const host_replay_state *p = &h->rp;
    if (host_replay(h, count, 0u, 0u, now) != PHASE_DONE) {
        return now - h->since > STEP_MS ? FAILB(h, "no end to a replay of %d", (int)count)
                                        : PHASE_RUN;
    }
    if (p->status != status || p->items != items || !p->ordered) {
        return FAILB(h, "replay of %d: status %d, %u items, ordered %d", (int)count,
                     (int)p->status, (unsigned)p->items, p->ordered);
    }
    return PHASE_DONE;
}

/* Runs the step h->step (0 to 11) one turn: PHASE_RUN, PHASE_DONE or PHASE_FAIL. */
static int run_step(host *h, uint64_t now) {
    static const int32_t refused[2] = {0, 61};
    switch (h->step) {
        case 0:
        case 1:
        case 2:
        case 3:
        case 4:
            return configure_step(h, &g_asks[h->step], now);
        case 5: {
            int rc = configure_step(h, &g_asks[5 + h->sub], now);
            if (rc == PHASE_DONE && h->sub == 0) {
                h->sub = 1;
                return PHASE_RUN;
            }
            return rc;
        }
        case 6:
        case 7:
            return readings_step(h, now);
        case 8:
            return replay_step(h, 1, 0, 1u, now);
        case 9:
            return replay_step(h, (int32_t)RING, 0, RING, now);
        case 10: {
            int rc = replay_step(h, refused[h->sub], TPP_LINK_STATUS_INVALID_ARGUMENT, 0u,
                                 now);
            if (rc == PHASE_DONE && h->sub < 1) {
                h->sub++;
                return PHASE_RUN;
            }
            return rc;
        }
        default:
            return replay_step(h, 10, 0, 10u, now);
    }
}

/** One turn of the bounds steps; PHASE_DONE after the last. */
int host_bounds_phase(host *h, uint64_t now) {
    int rc;
    if (h->since == 0u) {
        h->since = now;
    }
    rc = run_step(h, now);
    if (rc != PHASE_DONE) {
        return rc;
    }
    if (h->step == 2) {
        h->at3 = h->readings.count; /* what step 8 counts from */
    }
    printf("host: bounds %d: ok\n", h->step + 1);
    h->step++;
    h->sub = 0;
    h->since = now;
    return h->step >= HOST_BOUNDS_STEPS ? PHASE_DONE : PHASE_RUN;
}
