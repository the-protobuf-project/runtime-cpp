// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/services_cross/src/device_run.h The loop of the C device of the cross
 * test, the same for every case: arguments, the link over UDP on 127.0.0.1, the hub and
 * the transcript. @ingroup link_tests */
#ifndef DEVICE_RUN_H
#define DEVICE_RUN_H
#include <stdint.h>

#include "link/platforms/os/os.h"
#include "tpp/link_hub.h"

/** What differs between the cases: the table of the generated files and the services of
 * the device. */
typedef struct device_run_case {
    const char *name;            /* the case, as the plugin's tests/cases names it */
    const tpp_link_table *table; /* link_table of the generated table unit */
    uint32_t channels,
        max_message; /* LINK_TABLE_CHANNELS_NEEDED and LINK_TABLE_MAX_MESSAGE */
    int32_t (*attach)(
        tpp_link_hub *hub);         /* attaches every service, before the link exists */
    int32_t (*use)(tpp_link *link); /* gives every service the link and its codecs, and
                                       serves its calls */
    void (*tick)(uint64_t now_ms); /* publishes the readings that are due and goes on with
                                      a replay */
    void (*summary)(void);         /* prints what the services did */
} device_run_case;

/** Runs the device: device LOCAL_PORT PEER_PORT. Returns the exit code of the program (0
 * ok, 2 usage, 3 timeout, 4 port taken, 1 anything else). */
int device_run(const device_run_case *c, int argc, char **argv);

/** The time at which the device started, in tpp_os_now_ms() units. */
uint64_t device_run_started(void);
#endif
