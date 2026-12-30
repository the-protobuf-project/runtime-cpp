// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/examples/starter/esp32s3/main/wifi.c The Wi-Fi bring-up of the UDP variant
 * (wifi.h): the standard station of ESP-IDF, with its event group in static memory.
 * @ingroup link_examples */
#include "wifi.h"

#include <stdio.h>
#include <string.h>

#include "esp_event.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "nvs_flash.h"

#define GOT_IP_BIT 1u

static StaticEventGroup_t g_group_memory;
static EventGroupHandle_t g_group;

/* Connects at the start and after every loss; sets the bit when the station has an
 * address. */
static void on_event(void *arg, esp_event_base_t base, int32_t id, void *data) {
    (void)arg;
    (void)data;
    if (base == WIFI_EVENT &&
        (id == WIFI_EVENT_STA_START || id == WIFI_EVENT_STA_DISCONNECTED)) {
        (void)esp_wifi_connect();
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        (void)xEventGroupSetBits(g_group, GOT_IP_BIT);
    }
}

/* The non-volatile storage that the Wi-Fi driver keeps its calibration in; erased once if
 * it is full or of a newer version. */
static esp_err_t start_storage(void) {
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        err = nvs_flash_erase();
        if (err == ESP_OK) {
            err = nvs_flash_init();
        }
    }
    return err;
}

/* Every step of the bring-up, in order; the first failure ends it. */
static esp_err_t start_station(const char *ssid, const char *password) {
    wifi_config_t cfg;
    memset(&cfg, 0, sizeof cfg);
    strlcpy((char *)cfg.sta.ssid, ssid, sizeof cfg.sta.ssid);
    strlcpy((char *)cfg.sta.password, password, sizeof cfg.sta.password);
    cfg.sta.threshold.authmode =
        password[0] == '\0' ? WIFI_AUTH_OPEN : WIFI_AUTH_WPA2_PSK;
    esp_err_t err = start_storage();
    if (err == ESP_OK) {
        err = esp_netif_init();
    }
    if (err == ESP_OK) {
        err = esp_event_loop_create_default();
    }
    if (err == ESP_OK && esp_netif_create_default_wifi_sta() == NULL) {
        err = ESP_FAIL;
    }
    wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    if (err == ESP_OK) {
        err = esp_wifi_init(&init);
    }
    if (err == ESP_OK) {
        err = esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &on_event, NULL);
    }
    if (err == ESP_OK) {
        err = esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &on_event, NULL);
    }
    if (err == ESP_OK) {
        err = esp_wifi_set_mode(WIFI_MODE_STA);
    }
    if (err == ESP_OK) {
        err = esp_wifi_set_config(WIFI_IF_STA, &cfg);
    }
    if (err == ESP_OK) {
        err = esp_wifi_start();
    }
    return err;
}

/** Joins the Wi-Fi network ssid; true when it has an IP address within timeout_ms. */
bool starter_wifi_start(const char *ssid, const char *password, uint32_t timeout_ms) {
    if (ssid[0] == '\0') {
        printf("wifi: no SSID; set it under \"Starter device\" in menuconfig\n");
        return false;
    }
    g_group = xEventGroupCreateStatic(&g_group_memory);
    const esp_err_t err = start_station(ssid, password);
    if (err != ESP_OK) {
        printf("wifi: start failed: %s\n", esp_err_to_name(err));
        return false;
    }
    const EventBits_t bits = xEventGroupWaitBits(g_group, GOT_IP_BIT, pdFALSE, pdFALSE,
                                                 pdMS_TO_TICKS(timeout_ms));
    return (bits & GOT_IP_BIT) != 0u;
}
