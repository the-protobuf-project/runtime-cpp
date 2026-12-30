// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/examples/starter/host_replays.c The phases of ReplayReadings of the host of
   the computer test (host.h): in order with a slow consumer, refused, cancelled and past
   its deadline. Each one is called every turn until it says it is done, as the phases of
   host_phases.c, which runs them. @ingroup link_examples */
#include <inttypes.h>
#include <stdio.h>

#include "host.h"

#define SHORT_DEADLINE_MS                                                          \
    1500u /* the deadline that the deadline phase gives the call: far shorter than \
             THERMO_LINK_REPLAY_READINGS_DEFAULT_DEADLINE_MS (10 s) */
#define SLOW_MS                                                            \
    150u /* the consumer of the first replay: slower than the device sends \
          */
#define STUCK_MS                                                                        \
    500u /* the consumer of the replay that runs into its deadline: takes an item every \
            0.5 s, so that no item is refused nine times */
#define READINGS_BEFORE_REPLAY 15u

/* The ring in order, with a consumer slower than the device: the device waits for credit.
 */
int host_phase_replay(host *h, uint64_t now) {
    const host_replay_state *p = &h->rp;
    if (h->step == 0) {
        if (h->readings.count < READINGS_BEFORE_REPLAY) {
            return host_late(h, now, HOST_TIMEOUT_MS)
                       ? HOST_FAILF(h, "the ring has no %u readings",
                                    READINGS_BEFORE_REPLAY)
                       : PHASE_RUN;
        }
        h->mark = (uint64_t)(int64_t)h->readings.last;
        h->step = 1;
    }
    if (host_replay(h, 10, SLOW_MS, 0u, now) != PHASE_DONE) {
        return host_late(h, now, HOST_TIMEOUT_MS)
                   ? HOST_FAILF(h, "the replay did not end: %u items", (unsigned)p->items)
                   : PHASE_RUN;
    }
    if (p->status != 0 || p->items != 10u || !p->ordered) {
        return HOST_FAILF(h, "replay of 10: status %d, %u items, ordered %d",
                          (int)p->status, (unsigned)p->items, p->ordered);
    }
    if (p->last < (int32_t)h->mark || p->last > (int32_t)h->mark + 3 ||
        p->last - p->first != 9) {
        return HOST_FAILF(h, "replay of 10: %d to %d, the last reading was %d",
                          (int)p->first, (int)p->last, (int)h->mark);
    }
    printf(
        "host: ReplayReadings: 10 items in order, %d to %d, consumer slower than the "
        "device (%u ms an item), status 0\n",
        (int)p->first, (int)p->last, SLOW_MS);
    return PHASE_DONE;
}

/* A count outside 1..60 is refused with INVALID_ARGUMENT and no item. */
int host_phase_refused(host *h, uint64_t now) {
    static const int32_t counts[2] = {61, 0};
    if (host_replay(h, counts[h->step], 0u, 0u, now) != PHASE_DONE) {
        return host_late(h, now, HOST_TIMEOUT_MS)
                   ? HOST_FAILF(h, "no answer to a replay of %d", (int)counts[h->step])
                   : PHASE_RUN;
    }
    if (h->rp.status != TPP_LINK_STATUS_INVALID_ARGUMENT || h->rp.items != 0u) {
        return HOST_FAILF(h, "replay of %d: status %d, %u items", (int)counts[h->step],
                          (int)h->rp.status, (unsigned)h->rp.items);
    }
    printf(
        "host: ReplayReadings: count %d refused, status %d (INVALID_ARGUMENT), 0 items\n",
        (int)counts[h->step], (int)h->rp.status);
    return h->step++ == 0 ? PHASE_RUN : PHASE_DONE;
}

/* Cancels a replay that is running, then replays again: it works only when the ended step
 * of the device freed its state. */
int host_phase_cancel(host *h, uint64_t now) {
    const host_replay_state *p = &h->rp;
    if (h->step == 0) {
        if (p->state == 1 && p->offered > 0u && !h->cancelled) {
            (void)host_cancel(h, now);
        }
        if (host_replay(h, 60, REFUSE_ALL, 0u, now) != PHASE_DONE) {
            return host_late(h, now, HOST_TIMEOUT_MS)
                       ? HOST_FAILF(h, "the replay was not offered an item")
                       : PHASE_RUN;
        }
        if (p->status != TPP_LINK_STATUS_CANCELLED) {
            return HOST_FAILF(h, "cancelled replay: status %d", (int)p->status);
        }
        printf(
            "host: ReplayReadings: cancelled after the device offered an item, status %d "
            "(CANCELLED)\n",
            (int)p->status);
        h->step = 1;
        return PHASE_RUN;
    }
    if (host_replay(h, 5, 0u, 0u, now) != PHASE_DONE) {
        return host_late(h, now, HOST_TIMEOUT_MS)
                   ? HOST_FAILF(h,
                                "the replay after the cancel did not end: the device "
                                "kept its state")
                   : PHASE_RUN;
    }
    if (p->status != 0 || p->items != 5u || !p->ordered) {
        return HOST_FAILF(h, "replay after the cancel: status %d, %u items",
                          (int)p->status, (unsigned)p->items);
    }
    printf(
        "host: ReplayReadings: after the cancel, 5 items in order, %d to %d, status 0\n",
        (int)p->first, (int)p->last);
    return PHASE_DONE;
}

/* A replay that cannot end by itself runs into the deadline that the host gave the call
 * (1.5 s, both sides: the argument of the call, not the 10 s of the method), then another
 * one works. */
int host_phase_deadline(host *h, uint64_t now) {
    const host_replay_state *p = &h->rp;
    if (h->step == 0) {
        if (p->state == 0 && h->mark == 0u) {
            h->mark = now;
        }
        if (host_replay(h, 60, STUCK_MS, SHORT_DEADLINE_MS, now) != PHASE_DONE) {
            return host_late(h, now, (uint64_t)2u * SHORT_DEADLINE_MS)
                       ? HOST_FAILF(h, "the replay outlived its deadline")
                       : PHASE_RUN;
        }
        if (p->status != TPP_LINK_STATUS_DEADLINE_EXCEEDED ||
            now - h->mark < SHORT_DEADLINE_MS - 100u ||
            now - h->mark > SHORT_DEADLINE_MS + 1000u) {
            return HOST_FAILF(h, "deadline replay: status %d after %u ms", (int)p->status,
                              (unsigned)(now - h->mark));
        }
        printf(
            "host: ReplayReadings: deadline passed after %u ms, status %d "
            "(DEADLINE_EXCEEDED), %u items taken\n",
            (unsigned)(now - h->mark), (int)p->status, (unsigned)p->items);
        h->step = 1;
        return PHASE_RUN;
    }
    if (host_replay(h, 3, 0u, 0u, now) != PHASE_DONE) {
        return host_late(h, now, 2u * SHORT_DEADLINE_MS + HOST_TIMEOUT_MS)
                   ? HOST_FAILF(h,
                                "the replay after the deadline did not end: the device "
                                "kept its state")
                   : PHASE_RUN;
    }
    if (p->status != 0 || p->items != 3u || !p->ordered) {
        return HOST_FAILF(h, "replay after the deadline: status %d, %u items",
                          (int)p->status, (unsigned)p->items);
    }
    printf(
        "host: ReplayReadings: after the deadline, 3 items in order, %d to %d, status "
        "0\n",
        (int)p->first, (int)p->last);
    return PHASE_DONE;
}
