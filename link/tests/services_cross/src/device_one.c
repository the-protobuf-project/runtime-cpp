// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/services_cross/src/device_one.c The C device of the case
   two_services_one_package, for the cross test: the Thermometer and the Device service of
   acme.thermo.v1 on one link over UDP on 127.0.0.1, from the files that protoc-gen-link
   writes for role=device (copied in golden/one_package). It does what Script.kt in
   runtime-kotlin says. Usage: device_one LOCAL_PORT PEER_PORT. Exit code: 0 the host used
   the services and closed the link; 3 no end within 30 s; 4 the port is taken; 2 usage.
   @ingroup link_tests */
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>

#include "acme/thermo/v1/Device.service.h"
#include "device_run.h"
#include "link.table.h"
#include "payload.h"
#include "thermo_dev.h"

static const device_link_codecs g_device_codecs = {
    .struct_size = sizeof(device_link_codecs),
    .codec_id = TPP_LINK_CODEC_PROTOBUF,
    .report_uptime_request = DEVICE_LINK_REPORT_UPTIME_REQUEST_CODEC(
        acme_thermo_v1_ReportUptimeRequest_enc, acme_thermo_v1_ReportUptimeRequest_dec),
    .report_uptime_response = DEVICE_LINK_REPORT_UPTIME_RESPONSE_CODEC(
        acme_thermo_v1_ReportUptimeResponse_enc, acme_thermo_v1_ReportUptimeResponse_dec),
};

static thermo_dev g_thermo;
static device_link g_device;
static uint32_t g_uptime_calls;

/** ReportUptime: counts the call and answers the uptime. */
static int32_t on_report_uptime(void *user, const device_link_call_ctx *cx,
                                const acme_thermo_v1_ReportUptimeRequest *req,
                                uint64_t now) {
    acme_thermo_v1_ReportUptimeResponse rep;
    (void)user;
    (void)req;
    rep.uptime = from_ms(now - device_run_started());
    if (device_link_reply_report_uptime(cx, 0, &rep, now) != TPP_LINK_OK) {
        return TPP_LINK_E_BUSY;
    }
    g_uptime_calls++;
    printf("device: acme.thermo.v1.Device.ReportUptime served\n");
    return TPP_LINK_OK;
}

/** Attaches both services of this device, Thermometer and Device, to the hub. */
static int32_t attach(tpp_link_hub *hub) {
    int32_t rc = thermo_dev_attach(&g_thermo, hub, "acme.thermo.v1.Thermometer", 0);
    return rc != TPP_LINK_OK ? rc : device_link_attach(hub, &g_device);
}

/** The session is open: takes both services over the link and serves ReportUptime. */
static int32_t use(tpp_link *link) {
    int32_t rc = thermo_dev_use(&g_thermo, link);
    if (rc == TPP_LINK_OK) {
        rc = device_link_use(&g_device, link, &g_device_codecs);
    }
    if (rc == TPP_LINK_OK) {
        rc = device_link_serve_report_uptime(&g_device, on_report_uptime, NULL);
    }
    /* A second serve of one id is refused (INVALID_ARGUMENT) and keeps the first handler.
     */
    if (rc == TPP_LINK_OK && device_link_serve_report_uptime(&g_device, on_report_uptime,
                                                             NULL) == TPP_LINK_OK) {
        rc = TPP_LINK_E_BAD_STATE;
    }
    return rc;
}

/** One tick of the device: the thermometer publishes when it is due. */
static void tick(uint64_t now) {
    thermo_dev_tick(&g_thermo, now);
}

/** Prints what the device served, for the cross test to compare. */
static void summary(void) {
    thermo_dev_summary(&g_thermo);
    printf("device: acme.thermo.v1.Device: ReportUptime %" PRIu32 "\n", g_uptime_calls);
}

/// The device of the case with two services in one package; its exit code is that of
/// device_run.
int main(int argc, char **argv) {
    static const device_run_case the_case = {
        .name = "two_services_one_package",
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
