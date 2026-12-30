// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/examples/starter/host.h The host of the computer test: a C program with the
   generated files of the case starter_host that talks to the device of the starter over
   UDP on 127.0.0.1 and checks what the device does, step by step (host_phases.c and
   host_replays.c). The state it keeps is in struct host; the loop and the link are in
   host_test.c. @ingroup link_examples */
#ifndef STARTER_HOST_H
#define STARTER_HOST_H
#include <stdint.h>

#include "acme/thermo/v1/thermo.service.h"
#include "link/drivers/conn/conn.h"

/** What a phase returns: it goes on, it is finished, or it failed (host.why says why). */
enum {
    PHASE_RUN = 0,
    PHASE_DONE = 1,
    PHASE_FAIL = -1
};

/** The readings the host got from the topic PublishReading. */
typedef struct host_readings {
    uint32_t count;             /* how many arrived since the session opened */
    int32_t first, last;        /* the values of the first and of the last */
    uint64_t first_at, last_at; /* when they arrived, in milliseconds of the OS clock */
    uint64_t
        at[16]; /* the arrival times of the last 16: the reading number n is at[n % 16] */
    int ordered; /* 1 while every reading was the next one of the ramp */
} host_readings;

/** A ReplayReadings call: what the consumer does and what it got. */
typedef struct host_replay_state {
    int32_t count;       /* what was asked for */
    uint32_t pace_ms;    /* the consumer takes an item every pace_ms (0: at once);
                            REFUSE_ALL: it takes none */
    uint64_t next_ok_ms; /* the first moment the consumer takes the next item */
    uint32_t call_id, items, offered; /* the id of the call (for a cancel), items taken,
                                         items the device offered (taken or not) */
    int32_t first, last, status; /* the values of the first and the last item; the final
                                    status of the call */
    uint64_t uptime_ms;          /* the uptime of the last item: it must grow */
    int state;                   /* 0 idle, 1 asked, 2 done */
    int ordered; /* 1 while every item was the next one of the ramp, with a later uptime
                  */
} host_replay_state;

/** The pace of a consumer that takes no item at all. */
#define REFUSE_ALL 0xFFFFFFFFu

/** The host: caller storage, zero before host_setup. */
typedef struct host {
    tpp_link_hub hub;
    thermo_link svc;
    tpp_link_conn conn;
    int opened, lost; /* the session opened; it was lost */
    uint32_t agreed, schemas_equal;
    host_readings readings;
    host_replay_state rp;
    int cstate; /* ConfigureReporting: 0 idle, 1 asked, 2 answered */
    int32_t cstatus;
    uint64_t cinterval_ms; /* the interval of the answer */
    int phase, step;       /* the phase being run, and where it is */
    uint64_t phase_at;     /* when the phase began */
    uint64_t mark;         /* a time or a number that a phase keeps */
    int bounds; /* 1 when the case bounds runs in place of the eight phases (host_phase
                   then runs the session phase and host_bounds_phase) */
    int sub; /* the part of a step of the case bounds that is being asked (a step may ask
                more than once) */
    uint64_t since, base,
        at3; /* the case bounds: when the step began, the readings counted at its start,
                the readings counted when step 3 ended */
    uint32_t cancelled; /* the replay that runs was cancelled by the host */
    char why[96];       /* the reason of a PHASE_FAIL */
} host;

/** Asks ConfigureReporting(ms) once and waits for the answer: PHASE_RUN while it waits,
 * PHASE_DONE when it came (h->cstatus, h->cinterval_ms). */
int host_configure(host *h, uint32_t ms, uint64_t now);

/** As host_configure, with the request as it is: has_interval or not (a missing interval)
 * and any Duration, a negative one too. */
int host_configure_raw(host *h, int has_interval, google_protobuf_Duration interval,
                       uint64_t now);

/** The phase of the case bounds (host_bounds.c, the table of the starter README): twelve
 * steps over the limits of the contract; PHASE_DONE after "host: bounds passed". */
int host_bounds_phase(host *h, uint64_t now);

/**
 * Asks ReplayReadings(count) once with a consumer of that pace and waits for the end of
 * the call: PHASE_RUN meanwhile, PHASE_DONE when it ended (h->rp has the result).
 * deadline_ms is the deadline of the call in milliseconds; 0 is the default of the
 * method.
 */
int host_replay(host *h, int32_t count, uint32_t pace_ms, uint32_t deadline_ms,
                uint64_t now);

/** Cancels the replay that runs with the generated cancel function of the method; its
 * done function runs inside with CANCELLED. TPP_LINK_OK or a code of the link. */
int32_t host_cancel(host *h, uint64_t now);

/** Before the link: the hook of events, the service in the hub, the numbers of the table
 * into link_cfg. TPP_LINK_OK or a code of the hub. */
int32_t host_setup(host *h, tpp_link_config *link_cfg);

/** After the connect: gives the service the link and the codecs, and the handler of the
 * topic. */
int32_t host_start(host *h);

/** The longest that a phase waits for an answer, in milliseconds (host_phases.c and
 * host_replays.c). */
#define HOST_TIMEOUT_MS 10000u

/** Fails the phase with a reason: writes it to h->why (printf style) and is PHASE_FAIL.
 */
#define HOST_FAILF(h, ...) \
    ((void)snprintf((h)->why, sizeof(h)->why, __VA_ARGS__), PHASE_FAIL)

/** True when the phase runs too long. @param h the host @param now the time now
 * @param limit the most that the phase may take, in milliseconds @return non-zero when it
 * is late */
static inline int host_late(const host *h, uint64_t now, uint64_t limit) {
    return now - h->phase_at > limit;
}

/** Phase 5 (host_replays.c): the ring in order, with a consumer slower than the device,
 * so that the device waits for credit. PHASE_RUN, PHASE_DONE or PHASE_FAIL. */
int host_phase_replay(host *h, uint64_t now);

/** Phase 6 (host_replays.c): a count outside 1..60 is refused with INVALID_ARGUMENT and
 * no item. PHASE_RUN, PHASE_DONE or PHASE_FAIL. */
int host_phase_refused(host *h, uint64_t now);

/** Phase 7 (host_replays.c): cancels a replay that runs, then replays again, which works
 * only when the device freed its state. PHASE_RUN, PHASE_DONE or PHASE_FAIL. */
int host_phase_cancel(host *h, uint64_t now);

/** Phase 8 (host_replays.c): a replay runs into the deadline that the host gave the call,
 * then another one works. PHASE_RUN, PHASE_DONE or PHASE_FAIL. */
int host_phase_deadline(host *h, uint64_t now);

/** Runs the phase h->phase for one turn at the time now: PHASE_RUN, PHASE_DONE (h->phase
 * moves on) or PHASE_FAIL. After the last phase it returns PHASE_DONE with h->phase ==
 * HOST_PHASES. */
int host_phase(host *h, uint64_t now);

/** The shortest interval that the device accepts (the lower bound of the proto), in
 * milliseconds. */
#define HOST_MIN_INTERVAL_MS 100u

/** The number of phases of the eight-phase run; the case bounds has two (the session and
 * its twelve steps). */
#define HOST_PHASES 8
/** The number of steps of the case bounds. */
#define HOST_BOUNDS_STEPS 12
#endif
