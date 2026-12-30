// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/services_cross/src/host_two.c The C host of the case
   two_services_two_packages, for the cross test: two services with the same short name,
   acme.a.v1.Thermometer and acme.b.v1.Thermometer, on one link over UDP on 127.0.0.1,
   from the files that protoc-gen-link writes for role=host (copied in
   golden/two_services_two_packages_host). The code of each service is src/thermo_host.c
   with its names changed by the build (a_ and b_). Usage: host_two LOCAL_PORT PEER_PORT;
   see host_run.h. @ingroup link_tests */
#include "a_thermo_host.h"
#include "b_thermo_host.h"
#include "host_run.h"
#include "link.table.h"

#define TAG_B 2000

static a_thermo_host g_a;
static b_thermo_host g_b;

/** Attaches both thermometers the host calls, of package a and package b, to the hub. */
static int32_t attach(tpp_link_hub *hub) {
    int32_t rc = a_thermo_host_attach(&g_a, hub, "acme.a.v1.Thermometer", 0);
    return rc != TPP_LINK_OK
               ? rc
               : b_thermo_host_attach(&g_b, hub, "acme.b.v1.Thermometer", TAG_B);
}

/** The session is open: takes both thermometers over the link. */
static int32_t use(tpp_link *link) {
    int32_t rc = a_thermo_host_use(&g_a, link);
    return rc != TPP_LINK_OK ? rc : b_thermo_host_use(&g_b, link);
}

/* The services one after the other, as the Kotlin host does: the second begins when the
 * first is over. */
static int script(uint64_t now) {
    return a_thermo_host_step(&g_a, now) && b_thermo_host_step(&g_b, now);
}

/// The host of the case with two services in two packages; its exit code is that of
/// host_run.
int main(int argc, char **argv) {
    static const host_run_case the_case = {
        .name = "two_services_two_packages",
        .table = &link_table,
        .channels = LINK_TABLE_CHANNELS_NEEDED,
        .max_message = LINK_TABLE_MAX_MESSAGE,
        .attach = attach,
        .use = use,
        .script = script,
    };
    return host_run(&the_case, argc, argv);
}
