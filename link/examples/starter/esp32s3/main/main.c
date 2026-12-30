// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/examples/starter/esp32s3/main/main.c The starter device on an ESP32-S3: the
   device of ../../device.h over UDP on Wi-Fi or over Bluetooth (NimBLE), by Kconfig
   ("Starter device"). The program is the same for both: only the line that calls the
   factory differs. The temperature is the ramp of ramp.h, because the board code of this
   repository has no hook for the chip's own temperature sensor; the lines "device: ..."
   go to the console. It compiles and links for the ESP32-S3 and has never run on a
   device. The memory is static. @ingroup link_examples */
#include <stdint.h>
#include <stdio.h>

#include "device.h"
#include "link/platforms/os/os.h"
#include "ramp.h"
#include "report.h"
#include "sdkconfig.h"
#if CONFIG_STARTER_TRANSPORT_UDP
#include "link/drivers/udp/connect.h"
#include "wifi.h"
#else
#include "link/drivers/bluetooth/connect.h"
#endif

#define MEMORY_BYTES                                                                 \
    8192u /* the link and, for Bluetooth, its binding: connect says BUFFER_TOO_SMALL \
             when this is not enough */
#define WIFI_TIMEOUT_MS 30000u

static _Alignas(8) uint8_t g_memory[MEMORY_BYTES];
static device g_device;
static tpp_link_conn g_conn;
static ramp g_ramp;

/** The clock of the device: the OS port's milliseconds. */
static uint64_t clock_ms(void *user) {
    (void)user;
    return tpp_os_now_ms();
}

/* The transport of the build: opens the link of link_cfg in g_memory; the result of the
 * factory. */
static int32_t connect_link(const tpp_link_config *link_cfg) {
#if CONFIG_STARTER_TRANSPORT_UDP
    if (!starter_wifi_start(CONFIG_STARTER_WIFI_SSID, CONFIG_STARTER_WIFI_PASSWORD,
                            WIFI_TIMEOUT_MS)) {
        return TPP_LINK_E_IO;
    }
    const tpp_link_udp_options o = {TPP_LINK_HEAD(tpp_link_udp_options),
                                    .bind_port = CONFIG_STARTER_PORT, .mtu = DEVICE_UNIT};
    return tpp_link_udp_connect(&g_conn, CONFIG_STARTER_PEER, &o, link_cfg, g_memory,
                                sizeof g_memory);
#else
    const tpp_link_bluetooth_options o = {TPP_LINK_HEAD(tpp_link_bluetooth_options)};
    return tpp_link_bluetooth_connect(&g_conn, CONFIG_STARTER_NAME, &o, link_cfg,
                                      g_memory, sizeof g_memory);
#endif
}

/** The entry point of ESP-IDF: sets the device up, opens the link and turns the device
 * for ever. */
void app_main(void) {
    const device_config cfg = {.user = &g_ramp,
                               .now_ms = clock_ms,
                               .temperature = ramp_temperature,
                               .on_note = report_note,
                               .on_event = report_event};
    tpp_link_config link_cfg;
    uint64_t wake;
    int32_t rc = device_setup(&g_device, &cfg, &link_cfg);
    if (rc == TPP_LINK_OK) {
        rc = connect_link(&link_cfg);
    }
    if (rc == TPP_LINK_OK) {
        rc = device_start(&g_device, &g_conn);
    }
    if (rc != TPP_LINK_OK) {
        printf("device: set-up failed: %d\n", (int)rc);
        return;
    }
    printf("device: listening\n");
    for (;;) {
        (void)device_turn(&g_device, &wake);
        (void)tpp_link_conn_wait(&g_conn, wake);
    }
}
