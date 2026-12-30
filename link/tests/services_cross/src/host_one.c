// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/services_cross/src/host_one.c The C host of the case
   two_services_one_package, for the cross test: the Thermometer and the Device service of
   acme.thermo.v1 on one link over UDP on 127.0.0.1, from the files that protoc-gen-link
   writes for role=host (copied in golden/two_services_one_package_host). It does what
   HostProgram.kt in runtime-kotlin says. Usage: host_one LOCAL_PORT PEER_PORT. Exit code:
   0 every check held; 1 a reply differed from the script; 3 no end within 30 s; 4 the
   port is taken; 2 usage. @ingroup link_tests */
#include <inttypes.h>
#include <stdio.h>

#include "acme/thermo/v1/Device.service.h"
#include "host_run.h"
#include "link.table.h"
#include "payload.h"
#include "thermo_host.h"

static const device_link_codecs g_device_codecs = {
    .struct_size = sizeof(device_link_codecs),
    .codec_id = TPP_LINK_CODEC_PROTOBUF,
    .report_uptime_request = DEVICE_LINK_REPORT_UPTIME_REQUEST_CODEC(
        acme_thermo_v1_ReportUptimeRequest_enc, acme_thermo_v1_ReportUptimeRequest_dec),
    .report_uptime_response = DEVICE_LINK_REPORT_UPTIME_RESPONSE_CODEC(
        acme_thermo_v1_ReportUptimeResponse_enc, acme_thermo_v1_ReportUptimeResponse_dec),
};

static thermo_host g_thermo;
static device_link g_device;
static int g_turn, g_issued, g_done;
static int32_t g_status;
static uint64_t g_uptime_ms[2];

/** The answer of ReportUptime: keeps its status and the uptime. */
static void on_uptime(void *user, int32_t status,
                      const acme_thermo_v1_ReportUptimeResponse *rep, uint64_t now_ms) {
    (void)user;
    (void)now_ms;
    g_status = status;
    g_uptime_ms[g_turn] =
        rep != NULL ? millis(&rep->uptime) : 0u; /* rep is NULL unless status is 0 */
    g_done = 1;
}

/** Attaches both services the host calls, Thermometer and Device, to the hub. */
static int32_t attach(tpp_link_hub *hub) {
    int32_t rc = thermo_host_attach(&g_thermo, hub, "acme.thermo.v1.Thermometer", 0);
    return rc != TPP_LINK_OK ? rc : device_link_attach(hub, &g_device);
}

/** The session is open: takes both services over the link. */
static int32_t use(tpp_link *link) {
    int32_t rc = thermo_host_use(&g_thermo, link);
    return rc != TPP_LINK_OK ? rc : device_link_use(&g_device, link, &g_device_codecs);
}

/* ReportUptime twice: the first answer is not negative (a uint64_t cannot be), the second
 * is not smaller than the first. */
static int step_uptime(uint64_t now) {
    acme_thermo_v1_ReportUptimeRequest req = {0};
    int32_t rc;
    if (!g_issued) {
        rc = device_link_report_uptime(&g_device, &req, on_uptime, NULL, 0u, NULL, now);
        if (rc != TPP_LINK_OK && rc != TPP_LINK_E_WOULD_BLOCK) {
            host_run_mismatch(
                "acme.thermo.v1.Device.ReportUptime: refused here with %" PRId32, rc);
        }
        g_issued = rc == TPP_LINK_OK;
        return 0;
    }
    if (!g_done) {
        return 0;
    }
    g_issued = g_done = 0;
    if (g_status != 0) {
        host_run_mismatch("acme.thermo.v1.Device.ReportUptime: status %" PRId32,
                          g_status);
        return 0;
    }
    if (++g_turn < 2) {
        return 0;
    }
    if (g_uptime_ms[1] < g_uptime_ms[0]) {
        host_run_mismatch("acme.thermo.v1.Device.ReportUptime: %" PRIu64
                          " ms, then %" PRIu64 " ms",
                          g_uptime_ms[0], g_uptime_ms[1]);
        return 0;
    }
    printf("host: acme.thermo.v1.Device.ReportUptime: %" PRIu64 " ms, then %" PRIu64
           " ms\n",
           g_uptime_ms[0], g_uptime_ms[1]);
    return 1;
}

/** One step of the host's script: the thermometer's calls, then ReportUptime. */
static int script(uint64_t now) {
    return thermo_host_step(&g_thermo, now) && step_uptime(now);
}

/// The host of the case with two services in one package; its exit code is that of
/// host_run.
int main(int argc, char **argv) {
    static const host_run_case the_case = {
        .name = "two_services_one_package",
        .table = &link_table,
        .channels = LINK_TABLE_CHANNELS_NEEDED,
        .max_message = LINK_TABLE_MAX_MESSAGE,
        .attach = attach,
        .use = use,
        .script = script,
    };
    return host_run(&the_case, argc, argv);
}
