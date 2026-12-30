// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/services_cross/src/device_two.c The C device of the case
   two_services_two_packages, for the cross test: two services with the same short name,
   acme.a.v1.Thermometer and acme.b.v1.Thermometer, on one link over UDP on 127.0.0.1,
   from the files that protoc-gen-link writes for role=device (copied in
   golden/two_packages). The code of each service is src/thermo_dev.c with its names
   changed by the build (a_ and b_). Usage: device_two LOCAL_PORT PEER_PORT; see
   device_run.h. @ingroup link_tests */
#include "a_thermo_dev.h"
#include "b_thermo_dev.h"
#include "device_run.h"
#include "link.table.h"

#define TAG_B 2000

static a_thermo_dev g_a;
static b_thermo_dev g_b;

/** Attaches both thermometers, of package a and package b, to the hub. */
static int32_t attach(tpp_link_hub *hub) {
    int32_t rc = a_thermo_dev_attach(&g_a, hub, "acme.a.v1.Thermometer", 0);
    return rc != TPP_LINK_OK
               ? rc
               : b_thermo_dev_attach(&g_b, hub, "acme.b.v1.Thermometer", TAG_B);
}

/** The session is open: takes both thermometers over the link. */
static int32_t use(tpp_link *link) {
    int32_t rc = a_thermo_dev_use(&g_a, link);
    return rc != TPP_LINK_OK ? rc : b_thermo_dev_use(&g_b, link);
}

/** One tick of the device: each thermometer publishes when it is due. */
static void tick(uint64_t now) {
    a_thermo_dev_tick(&g_a, now);
    b_thermo_dev_tick(&g_b, now);
}

/** Prints what each thermometer served, for the cross test to compare. */
static void summary(void) {
    a_thermo_dev_summary(&g_a);
    b_thermo_dev_summary(&g_b);
}

/// The device of the case with two services in two packages; its exit code is that of
/// device_run.
int main(int argc, char **argv) {
    static const device_run_case the_case = {
        .name = "two_services_two_packages",
        .table = &link_table,
        .channels = LINK_TABLE_CHANNELS_NEEDED,
        .max_message = LINK_TABLE_MAX_MESSAGE,
        .attach = attach,
        .use = use,
        .tick = tick,
        .summary = summary,
    };
    return device_run(&the_case, argc, argv);
}
