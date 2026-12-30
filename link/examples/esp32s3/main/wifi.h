// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/examples/esp32s3/main/wifi.h
 * The Wi-Fi bring-up of the UDP variant: the application's own code, not Link's. It joins
 * a network as a station and returns when the device has an address.
 * @ingroup link_examples */
#ifndef TPP_LINK_EXAMPLES_ESP32S3_MAIN_WIFI_H_
#define TPP_LINK_EXAMPLES_ESP32S3_MAIN_WIFI_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Starts Wi-Fi as a station on the network ssid (password empty: an open network) and
 * waits up to timeout_ms for an address; it reconnects by itself later. False for an
 * empty ssid (nothing is started), for a refusal of ESP-IDF and when no address came in
 * time. Call it once, from one task, before the first step, and after
 * example_storage_start (storage.h): the Wi-Fi driver keeps its calibration in NVS, which
 * this function does not start.
 */
bool example_wifi_start(const char *ssid, const char *password, uint32_t timeout_ms);

/**
 * Starts a Wi-Fi network of the device's own (WPA2, one client, no router needed; the
 * device is 192.168.4.1), waits for the first client and writes its address ("a.b.c.d",
 * at least 16 bytes) to address: the app runs there. A later client with another address
 * restarts the device. False for an empty name, a password below 8 characters and a
 * refusal of ESP-IDF. Call it once, in place of example_wifi_start.
 */
bool example_wifi_own(const char *ssid, const char *password, char *address, size_t size);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_EXAMPLES_ESP32S3_MAIN_WIFI_H_ */
