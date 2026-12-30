// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/examples/esp32s3/main/main_c.c The thermometer device on an ESP32-S3 in C:
   the twin of main.cpp and of examples/thermometer/device.hpp, with the same behaviour
   through the C factories (tpp_link_bluetooth_connect or tpp_link_udp_connect, by
   Kconfig), tpp_link_conn_step and tpp_link_conn_wait. It serves SetInterval, publishes a
   reading with an acknowledgement every interval, and loops: step, then wait until the
   time that step gave back. The payloads are four bytes, as in thermometer/contract.hpp.
   It compiles and links for the ESP32-S3 (its C++ twin ran on a board over Bluetooth; the
   C twin has not run: README.md). The memory is static; Link allocates nothing.
   @ingroup link_examples */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "link/drivers/conn/conn.h"
#include "link/platforms/os/os.h"
#include "sdkconfig.h"
#include "storage.h"
#if CONFIG_LINK_EXAMPLE_TRANSPORT_UDP
#include "link/drivers/udp/connect.h"
#include "wifi.h"
#else
#include "link/drivers/bluetooth/connect.h"
#endif

#define ID_READING 32u /* table position 1, channel 1: the readings, acknowledged */
#define ID_SET_INTERVAL \
    33u /* table position 2, channel 2: the call that sets the interval */
#define MIN_INTERVAL_MS                                                   \
    100u /* the shortest interval accepted; a shorter one is refused with \
            INVALID_ARGUMENT, not raised (kMinIntervalMs of contract.hpp) */
#define MAX_INTERVAL_MS                                                           \
    60000u /* the longest interval accepted; a longer one is refused, not lowered \
              (kMaxIntervalMs of contract.hpp) */
#define MEMORY_BYTES                                                                     \
    5120u /* the link (2144 bytes here) and, for Bluetooth, its binding (4752 in all, as \
             tpp_link_bluetooth_memory_size says on a computer) */

static _Alignas(8) uint8_t g_memory[MEMORY_BYTES];
static const uint8_t g_codecs[1] = {TPP_LINK_CODEC_RAW};
static tpp_link_conn g_conn;
static uint64_t g_due_ms; /* when the next reading is due */
static uint32_t g_interval_ms = 1000u;
static uint32_t g_sent;         /* the readings published */
static uint32_t g_acknowledged; /* the readings acknowledged */
static int g_in_flight; /* a reading waits for its acknowledgement: the link allows one */

/* SetInterval: answers with the interval, which takes effect at the next reading. BUSY
 * when nothing could be queued, so that the caller sends it again. */
static int32_t on_request(void *user, const tpp_link_request *rq) {
    (void)user;
    uint32_t ms = 0u;
    if (rq->id != ID_SET_INTERVAL) {
        return TPP_LINK_E_NO_HANDLER;
    }
    if (rq->payload_len != sizeof ms) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    memcpy(&ms, rq->payload, sizeof ms);
    const uint64_t now = tpp_os_now_ms();
    if (ms < MIN_INTERVAL_MS ||
        ms > MAX_INTERVAL_MS) { /* outside the contract (100 ms to 60 s, as
                                   thermometer/contract.hpp): refused, nothing changes */
        return tpp_link_reply(rq->link, rq->call_id, TPP_LINK_STATUS_INVALID_ARGUMENT,
                              NULL, 0u, now) == TPP_LINK_OK
                   ? TPP_LINK_OK
                   : TPP_LINK_E_BUSY;
    }
    if (tpp_link_reply(rq->link, rq->call_id, 0, rq->payload, rq->payload_len, now) !=
        TPP_LINK_OK) {
        return TPP_LINK_E_BUSY;
    }
    g_interval_ms = ms;
    printf("device: interval is now %u ms\n", (unsigned)ms);
    return TPP_LINK_OK;
}

/* The acknowledgement of a reading, or its failure (the session was lost). */
static void on_result(void *user, const tpp_link_result *r) {
    (void)user;
    g_in_flight = 0;
    if (r->status == 0u) {
        g_acknowledged++;
    }
}

/* Publishes the next reading and schedules the one after it; a refusal (the queue is
 * full) is tried again in 100 ms. */
static void publish(tpp_link *link, uint64_t now) {
    const int32_t centi_c =
        2150 + (int32_t)(g_sent %
                         100u); /* a stand-in for a sensor: 21.50 C, then a little more */
    uint8_t body[sizeof centi_c];
    memcpy(body, &centi_c, sizeof body);
    const tpp_link_publish_args pa = {TPP_LINK_HEAD(tpp_link_publish_args),
                                      .payload = body,
                                      .on_result = on_result,
                                      .channel = 1u,
                                      .id = ID_READING,
                                      .flags = TPP_LINK_PUB_ACK,
                                      .payload_len = sizeof body};
    const int done = tpp_link_publish(link, &pa, now) == TPP_LINK_OK;
    g_in_flight = done;
    g_sent += done ? 1u : 0u;
    g_due_ms = now + (done ? g_interval_ms : 100u);
}

/* One round: publishes when the session is open, no reading waits and the time has come;
 * then steps. Gives back when to come back; 0 on an error of the link. */
static int step(uint64_t now, uint64_t *next) {
    tpp_link *link = tpp_link_conn_link(&g_conn);
    if (!g_in_flight && now >= g_due_ms &&
        tpp_link_get_state(link) == TPP_LINK_STATE_OPEN) {
        publish(link, now);
    }
    if (tpp_link_conn_step(&g_conn, now, next) != TPP_LINK_OK) {
        return 0;
    }
    if (!g_in_flight && tpp_link_get_state(link) == TPP_LINK_STATE_OPEN &&
        g_due_ms < *next) {
        *next = g_due_ms; /* a reading is due then, not by an event */
    }
    return 1;
}

/** The entry point of ESP-IDF: opens the link over UDP or Bluetooth and steps it for
 * ever. */
void app_main(void) {
    if (!example_storage_start()) { /* NVS first, for every configuration: the radio keeps
                                       its calibration there */
        return;
    }
    const tpp_link_config cfg = {TPP_LINK_HEAD(tpp_link_config),
                                 .codecs = g_codecs,
                                 .on_request = on_request,
                                 .max_packet = 244,
                                 .mtu = 244,
                                 .channels = 4,
                                 .max_message = 64,
                                 .rx_slots = 2,
                                 .tx_slots = 2,
                                 .max_calls = 4,
                                 .names_count = 2,
                                 .names_digest = 0x7E31u,
                                 .codecs_len = 1};
#if CONFIG_LINK_EXAMPLE_TRANSPORT_UDP
    if (!example_wifi_start(CONFIG_LINK_EXAMPLE_WIFI_SSID,
                            CONFIG_LINK_EXAMPLE_WIFI_PASSWORD, 30000u)) {
        return;
    }
    const tpp_link_udp_options o = {TPP_LINK_HEAD(tpp_link_udp_options),
                                    .bind_port = CONFIG_LINK_EXAMPLE_PORT};
    const int32_t rc = tpp_link_udp_connect(&g_conn, CONFIG_LINK_EXAMPLE_PEER, &o, &cfg,
                                            g_memory, sizeof g_memory);
#else
    const tpp_link_bluetooth_options o = {TPP_LINK_HEAD(tpp_link_bluetooth_options)};
    const int32_t rc = tpp_link_bluetooth_connect(&g_conn, CONFIG_LINK_EXAMPLE_NAME, &o,
                                                  &cfg, g_memory, sizeof g_memory);
#endif
    if (rc != TPP_LINK_OK) {
        printf("link: connect failed: %d\n", (int)rc);
        return;
    }
    uint64_t next = 0u;
    while (step(tpp_os_now_ms(), &next)) {
        (void)tpp_link_conn_wait(&g_conn, next);
    }
    tpp_link_conn_close(&g_conn);
}
