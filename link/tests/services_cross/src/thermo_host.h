// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/tests/services_cross/src/thermo_host.h One Thermometer service of the C host of the cross test: what //link/tests/twoservices (Script.kt, HostProgram.kt) says a host does, written against the generated host API. @ingroup link_tests */
#ifndef THERMO_HOST_H
#define THERMO_HOST_H
#include "acme/thermo/v1/Thermometer.service.h"

/** The service, its numbers and where the script of the service is. The generated service object is the first member. */
typedef struct thermo_host {
    thermo_link svc;
    const char *name;                 /**< the proto name, for the transcript */
    int32_t tag;                      /**< shifts every number of the service, so that a reply of another service is seen */
    int phase;                        /**< where the script is: topic, ConfigureReporting, ReplayReadings, a refused ReplayReadings, over */
    int turn;                         /**< the call of the phase: which ConfigureReporting, which replay */
    int issued, done;                 /**< a call is on its way; its done function ran */
    int32_t status;                   /**< the final status of the call that ran last */
    uint32_t reply_ms, items;         /**< what it brought: the interval of the reply, the items of the stream */
    uint64_t began_ms;                /**< when the replay of ten was asked for */
    uint32_t readings;                /**< the readings of the topic taken in the phase of the topic */
    int32_t centi[3], seqs[3];        /**< the temperature and the number of each of them */
} thermo_host;

/** Before the link exists: puts the service in the hub. */
int32_t thermo_host_attach(thermo_host *h, tpp_link_hub *hub, const char *name, int32_t tag);

/** After connect: gives the service its link and its codecs and subscribes to the topic. */
int32_t thermo_host_use(thermo_host *h, tpp_link *link);

/** One step of the script of the service: three readings of the topic, ConfigureReporting twice, a replay of ten with a slow consumer, a replay of 61 that is refused. Non-zero when it is over. */
int thermo_host_step(thermo_host *h, uint64_t now_ms);
#endif
