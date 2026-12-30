// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/tests/services_cross/src/thermo_dev.h One Thermometer service of the C device of the cross test: what //link/tests/twoservices (Script.kt) says a device does, written against the generated device API. @ingroup link_tests */
#ifndef THERMO_DEV_H
#define THERMO_DEV_H
#include "acme/thermo/v1/Thermometer.service.h"

/** The service, its numbers and what the device keeps for it. The generated service object is the first member. */
typedef struct thermo_dev {
    thermo_link svc;
    tpp_link *link;                                    /* set by thermo_dev_use */
    const char *name;                                  /* the proto name, for the transcript */
    int32_t tag;                                       /* shifts every number of the service, so that a reply of another service is seen */
    uint32_t seq, interval_ms;                         /* the number of the next reading of the topic, and the time between two */
    uint64_t next_ms;                                  /* when the next reading is due */
    uint32_t configured, replayed, refused, published; /* what the device did, for the summary */
    struct {
        thermo_link_call_ctx cx; /* a handler may copy the context of its call */
        uint32_t at, end;        /* the next stored reading and the end of the replay */
        int active;
    } replay;
} thermo_dev;

/** Before the link exists: puts the service in the hub. */
int32_t thermo_dev_attach(thermo_dev *d, tpp_link_hub *hub, const char *name, int32_t tag);

/** After connect: gives the service its link and its codecs and serves ConfigureReporting and ReplayReadings. */
int32_t thermo_dev_use(thermo_dev *d, tpp_link *link);

/** Publishes the next reading when it is due and sends the next item of a replay that runs. Call it in the loop, after a step. */
void thermo_dev_tick(thermo_dev *d, uint64_t now_ms);

/** The one line of the summary. */
void thermo_dev_summary(const thermo_dev *d);
#endif
