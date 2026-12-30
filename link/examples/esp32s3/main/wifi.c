// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/examples/esp32s3/main/wifi.c The Wi-Fi bring-up of the UDP and MQTT
 * variants (wifi.h): the standard station of ESP-IDF, with its event group in static
 * memory, or a network of the device's own. NVS is started by storage.c.
 * @ingroup link_examples */
#include "wifi.h"

#include <stdatomic.h>
#include <stdio.h>
#include <string.h>

#include "esp_event.h"
#include "esp_netif.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/task.h"

#define GOT_IP_BIT 1u

static StaticEventGroup_t g_group_memory;
static EventGroupHandle_t g_group;

/* Connects at the start and after every loss; sets the bit when the station has an
 * address. */
static void on_event(void *arg, esp_event_base_t base, int32_t id, void *data) {
    (void)arg;
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        const wifi_event_sta_disconnected_t *lost =
            (const wifi_event_sta_disconnected_t *)data;
        printf(
            "wifi: not connected, reason %u, signal %d dBm (201: no such network on 2.4 "
            "GHz; 15, 202 or 204: check the password); trying again\n",
            (unsigned)lost->reason, (int)lost->rssi);
    }
    if (base == WIFI_EVENT &&
        (id == WIFI_EVENT_STA_START || id == WIFI_EVENT_STA_DISCONNECTED)) {
        (void)esp_wifi_connect();
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        (void)xEventGroupSetBits(g_group, GOT_IP_BIT);
    }
}

static _Atomic uint32_t
    g_client; /* the address of the first client, in network order; 0: none yet */

/* Keeps the address that the network of the device gave to its first client: the app runs
 * there. */
static void on_client(void *arg, esp_event_base_t base, int32_t id, void *data) {
    (void)arg;
    (void)base;
    if (id == IP_EVENT_ASSIGNED_IP_TO_CLIENT) {
        const ip_event_assigned_ip_to_client_t *client =
            (const ip_event_assigned_ip_to_client_t *)data;
        printf("wifi: a client joined and has the address " IPSTR "\n",
               IP2STR(&client->ip));
        if (g_client == 0u) {
            g_client = client->ip.addr;
        } else if (g_client != client->ip.addr) {
            printf(
                "wifi: another address than the first client had: starting again\n"); /* the
                                                                                         peer of the link is fixed when it is made */
            esp_restart();
        }
    }
}

/** Opens a Wi-Fi network of its own and waits for the app to join; writes the app's
 * address into address. Returns false when it could not. */
bool example_wifi_own(const char *ssid, const char *password, char *address,
                      size_t size) {
    wifi_config_t cfg;
    memset(&cfg, 0, sizeof cfg);
    strlcpy((char *)cfg.ap.ssid, ssid, sizeof cfg.ap.ssid);
    strlcpy((char *)cfg.ap.password, password, sizeof cfg.ap.password);
    cfg.ap.channel = 6;
    cfg.ap.max_connection = 1;
    cfg.ap.authmode = WIFI_AUTH_WPA2_PSK;
    if (ssid[0] == '\0' || strlen(password) < 8u) {
        printf(
            "wifi: a network of its own needs a name and a password of at least 8 "
            "characters\n");
        return false;
    }
    esp_err_t err = esp_netif_init();
    if (err == ESP_OK) {
        err = esp_event_loop_create_default();
    }
    if (err == ESP_OK && esp_netif_create_default_wifi_ap() == NULL) {
        err = ESP_FAIL;
    }
    wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    if (err == ESP_OK) {
        err = esp_wifi_init(&init);
    }
    if (err == ESP_OK) {
        err = esp_event_handler_register(IP_EVENT, ESP_EVENT_ANY_ID, &on_client, NULL);
    }
    if (err == ESP_OK) {
        err = esp_wifi_set_mode(WIFI_MODE_AP);
    }
    if (err == ESP_OK) {
        err = esp_wifi_set_config(WIFI_IF_AP, &cfg);
    }
    if (err == ESP_OK) {
        err = esp_wifi_start();
    }
    printf("wifi: own network \"%s\": %s\n", ssid, esp_err_to_name(err));
    if (err != ESP_OK) {
        return false;
    }
    while (g_client == 0u) {
        vTaskDelay(pdMS_TO_TICKS(50)); /* the link needs the address of the app */
    }
    const esp_ip4_addr_t client = {.addr = g_client};
    return esp_ip4addr_ntoa(&client, address, (int)size) != NULL;
}

/* Every step of the bring-up, in order; the first failure ends it. */
static esp_err_t start_station(const char *ssid, const char *password) {
    wifi_config_t cfg;
    memset(&cfg, 0, sizeof cfg);
    strlcpy((char *)cfg.sta.ssid, ssid, sizeof cfg.sta.ssid);
    strlcpy((char *)cfg.sta.password, password, sizeof cfg.sta.password);
    cfg.sta.threshold.authmode =
        password[0] == '\0' ? WIFI_AUTH_OPEN : WIFI_AUTH_WPA2_PSK;
    esp_err_t err = esp_netif_init();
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
bool example_wifi_start(const char *ssid, const char *password, uint32_t timeout_ms) {
    if (ssid[0] == '\0') {
        printf("wifi: no SSID; set it under \"Thermometer example\" in menuconfig\n");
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
