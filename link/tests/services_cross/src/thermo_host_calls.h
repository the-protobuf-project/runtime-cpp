// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/services_cross/src/thermo_host_calls.h What thermo_host.c and
 * thermo_host_calls.c share: the phases of the script, the uptime step of the readings,
 * and the steps of the two calls. @ingroup link_tests */
#ifndef THERMO_HOST_CALLS_H
#define THERMO_HOST_CALLS_H
#include <stdint.h>

#include "thermo_host.h"

/** The milliseconds of uptime between two readings of the device. */
#define STEP_MS 100

/** Where the script of the service is (the phase of thermo_host). */
enum {
    PH_IDLE,
    PH_TOPIC,
    PH_CONFIG,
    PH_REPLAY,
    PH_REFUSED,
    PH_OVER
};

/** The ConfigureReporting phase: asks for each interval of the script and checks the one
 * the device answered. */
void thermo_host_step_config(thermo_host *h, uint64_t now);

/** A replay of ten readings, then one of 61 that the device refuses from inside its start
 * step. */
void thermo_host_step_replay(thermo_host *h, uint64_t now);
#endif
