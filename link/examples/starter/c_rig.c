// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/examples/starter/c_rig.c The C device on a wire in memory, for tests
 * (c_rig.h). The state is static: one device at a time. @ingroup link_examples */
#include "c_rig.h"

#include "device.h"
#include "link/drivers/memory/connect.h"
#include "ramp.h"

#define MEMORY_BYTES 8192u

static _Alignas(8) uint8_t g_memory[MEMORY_BYTES];
static device g_device;
static tpp_link_conn g_conn;
static ramp g_ramp;
static uint64_t g_now;
static uint32_t g_finished;

/** The clock of the rig: the test's own milliseconds. */
static uint64_t clock_ms(void *user) {
    (void)user;
    return g_now;
}

/** The note hook of the device: counts the replays that finished. */
static void count_note(void *user, const device_note *n) {
    (void)user;
    if (n->kind == DEVICE_NOTE_REPLAY_FINISHED) {
        g_finished++;
    }
}

/** Opens the C device on end of the wire pair at time now; the result of the set-up. */
int32_t c_rig_open(void *pair, uint32_t end, uint64_t now) {
    device_config cfg = {.user = &g_ramp,
                         .now_ms = clock_ms,
                         .temperature = ramp_temperature,
                         .on_note = count_note};
    tpp_link_config link_cfg;
    int32_t rc;
    c_rig_close();
    g_now = now;
    g_finished = 0u;
    g_ramp = (ramp){0u};
    rc = device_setup(&g_device, &cfg, &link_cfg);
    if (rc != TPP_LINK_OK || tpp_link_conn_memory_size(&link_cfg) > sizeof g_memory) {
        return rc != TPP_LINK_OK ? rc : TPP_LINK_E_BUFFER_TOO_SMALL;
    }
    rc = tpp_link_memory_connect(&g_conn, (tpp_host_pair *)pair, end, NULL, &link_cfg,
                                 g_memory, sizeof g_memory);
    return rc != TPP_LINK_OK ? rc : device_start(&g_device, &g_conn);
}

/** One turn of the device at time now. */
void c_rig_turn(uint64_t now) {
    uint64_t wake;
    g_now = now;
    (void)device_turn(&g_device, &wake);
}

/** The readings that the device took. */
uint32_t c_rig_readings(void) {
    return g_device.total;
}

/** The replays that finished. */
uint32_t c_rig_finished(void) {
    return g_finished;
}

/** The packets that the link refused as busy. */
uint32_t c_rig_busy(void) {
    tpp_link_counters c = {TPP_LINK_HEAD(tpp_link_counters)};
    return tpp_link_get_counters(tpp_link_conn_link(&g_conn), &c) == TPP_LINK_OK
               ? c.refused_busy
               : 0u;
}

/** Closes the conn of the device. */
void c_rig_close(void) {
    tpp_link_conn_close(&g_conn);
}
