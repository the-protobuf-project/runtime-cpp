/**
 * @file wifi.h
 * The Wi-Fi bring-up of the UDP variant: the application's own code, not Link's. It joins a network as a station and returns when the device has an address.
 */
#ifndef TPP_LINK_EXAMPLES_ESP32S3_MAIN_WIFI_H_
#define TPP_LINK_EXAMPLES_ESP32S3_MAIN_WIFI_H_

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Starts Wi-Fi as a station on the network ssid (password empty: an open network) and waits up to timeout_ms for an address; it reconnects by itself later.
 * False for an empty ssid (nothing is started), for a refusal of ESP-IDF and when no address came in time. Call it once, from one task, before the first step,
 * and after example_storage_start (storage.h): the Wi-Fi driver keeps its calibration in NVS, which this function does not start.
 */
bool example_wifi_start(const char *ssid, const char *password, uint32_t timeout_ms);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_EXAMPLES_ESP32S3_MAIN_WIFI_H_ */
