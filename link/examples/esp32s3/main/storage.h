// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/examples/esp32s3/main/storage.h
 * The non-volatile storage of the example, started once for every configuration: the
 * application's own code, not Link's. ESP-IDF's radio drivers keep their calibration data
 * in it (the PHY of Bluetooth and of Wi-Fi), so it must be running before the radio
 * starts; without it the calibration is redone at every start.
 * @ingroup link_examples */
#ifndef TPP_LINK_EXAMPLES_ESP32S3_MAIN_STORAGE_H_
#define TPP_LINK_EXAMPLES_ESP32S3_MAIN_STORAGE_H_

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Starts NVS (the partition labelled "nvs"): erases it once and starts again when it is
 * full or written by a newer version, as ESP-IDF's examples do. True when it runs. False
 * when ESP-IDF refused (a message with the error name was printed). Call it once, from
 * app_main, before the first call that starts a radio.
 */
bool example_storage_start(void);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_EXAMPLES_ESP32S3_MAIN_STORAGE_H_ */
