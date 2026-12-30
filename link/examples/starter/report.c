// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/examples/starter/report.c The lines of report.h. @ingroup link_examples */
#include "report.h"

#include <inttypes.h>
#include <stdio.h>

/** Prints the session events (open with the names both sides agree on, lost) and the
 * calls that ended. */
void report_event(void *user, const tpp_link_event *e) {
    (void)user;
    if (e->code == TPP_LINK_EV_OPEN) {
        tpp_link_peer_info info = {TPP_LINK_HEAD(tpp_link_peer_info)};
        if (tpp_link_get_peer_info(e->link, &info) == TPP_LINK_OK) {
            printf("device: session open: names agreed %" PRIu32 ", schemas equal %s\n",
                   info.agreed_names, info.schemas_equal != 0u ? "true" : "false");
        }
    } else if (e->code == TPP_LINK_EV_LOST) {
        printf("device: session closed (lost)\n");
    } else if (e->code == TPP_LINK_EV_CALL_CANCELLED) {
        printf("device: call %d cancelled by the host\n", (int)e->arg);
    } else if (e->code == TPP_LINK_EV_CALL_EXPIRED) {
        printf("device: call %d expired (deadline passed)\n", (int)e->arg);
    }
}

/** Prints a note of the device: the first readings, replays and configurations. */
void report_note(void *user, const device_note *n) {
    static const char service[] = "acme.thermo.v1.Thermometer";
    (void)user;
    switch (n->kind) {
        case DEVICE_NOTE_PUBLISHED: /* the first five readings and then every tenth: the
                                       transcript stays short at 100 ms */
            if (n->a >= 5 && n->a % 10 != 0) {
                break;
            }
            printf("device: %s.PublishReading: reading %" PRId64 " is %" PRId64
                   " centi-celsius\n",
                   service, n->a, n->b);
            break;
        case DEVICE_NOTE_CONFIGURED:
            printf("device: interval %" PRId64 " ms\n", n->b);
            break;
        case DEVICE_NOTE_CONFIGURE_REFUSED:
            printf("device: refused ConfigureReporting\n");
            break;
        case DEVICE_NOTE_REPLAY_STARTED:
            printf("device: %s.ReplayReadings served: %" PRId64 " asked, %" PRId64
                   " in the ring\n",
                   service, n->a, n->b);
            break;
        case DEVICE_NOTE_REPLAY_REFUSED:
            printf("device: refused ReplayReadings\n");
            break;
        case DEVICE_NOTE_REPLAY_FINISHED:
            printf("device: %s.ReplayReadings finished: %" PRId64 " readings sent\n",
                   service, n->a);
            break;
        case DEVICE_NOTE_REPLAY_ENDED:
            printf("device: %s.ReplayReadings ended: status %" PRId64 " (%s)\n", service,
                   n->a,
                   n->a == TPP_LINK_STATUS_CANCELLED           ? "cancelled"
                   : n->a == TPP_LINK_STATUS_DEADLINE_EXCEEDED ? "deadline exceeded"
                   : n->a == TPP_LINK_STATUS_UNAVAILABLE       ? "session lost"
                                                               : "other");
            break;
        default:
            break;
    }
}
