// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/boards/esp32s3/board.c The board "esp32s3": the nonce source over
 * esp_random, with a refusal where ESP-IDF lets it be known, and the UART table of
 * Kconfig; see board.h. @ingroup link_boards */
#include "board.h"
#include "board_config.h"

#include <stddef.h>

#include "bootloader_random.h"
#include "esp_random.h"

#if CONFIG_TPP_LINK_ENTROPY_BT
#include "esp_bt.h"
#endif
#if CONFIG_TPP_LINK_ENTROPY_WIFI
/* esp_wifi.h reaches FreeRTOS.h and, through it, xt_utils.h of ESP-IDF 6.1.0, whose
 * inline functions trip -Wsign-conversion of the warnings that hold this file. */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wsign-conversion"
#include "esp_wifi.h"
#pragma GCC diagnostic pop
#endif

/** Non-zero while tpp_board_entropy_enable has the ADC source on. Plain GCC atomics, as
 * in link/drivers/shared/handover.c. */
static int s_adc_source;

void tpp_board_entropy_enable(void) {
    if (__atomic_load_n(&s_adc_source, __ATOMIC_ACQUIRE) == 0) {
        bootloader_random_enable();
        __atomic_store_n(&s_adc_source, 1,
                         __ATOMIC_RELEASE); /* after the source is on, so that the nonce
                                               never trusts a source still starting */
    }
}

void tpp_board_entropy_disable(void) {
    if (__atomic_exchange_n(&s_adc_source, 0, __ATOMIC_ACQ_REL) != 0) {
        bootloader_random_disable();
    }
}

/** True when one of the sources of the list in board.h can be seen (or was promised). A
 * build where esp_random is a fixed pattern never has one. @return 1 when a source is
 * seen, else 0 */
static int entropy_seen(void) {
#if CONFIG_ESP_BRINGUP_BYPASS_RANDOM_SETTING
    return 0;
#else
#if CONFIG_TPP_LINK_ENTROPY_ASSERTED
    return 1;
#else
    if (__atomic_load_n(&s_adc_source, __ATOMIC_ACQUIRE) != 0) {
        return 1;
    }
#if CONFIG_TPP_LINK_ENTROPY_BT
    if (esp_bt_controller_get_status() == ESP_BT_CONTROLLER_STATUS_ENABLED) {
        return 1;
    }
#endif
#if CONFIG_TPP_LINK_ENTROPY_WIFI
    wifi_mode_t mode = WIFI_MODE_NULL;
    if (esp_wifi_get_mode(&mode) == ESP_OK && mode != WIFI_MODE_NULL) {
        return 1;
    }
#endif
    return 0;
#endif
#endif
}

uint32_t tpp_board_nonce(void *user) {
    (void)user;
    if (!entropy_seen()) {
        return 0u;
    }
    for (uint32_t tries = 0u; tries < 8u; tries++) {
        const uint32_t n = esp_random();
        if (n != 0u) {
            return n;
        }
    }
    return 0u;
}

/** One entry per UART that Kconfig lists; the macro reads the symbols of UART n. */
#define TPP_UART_ENTRY(n)                                                 \
    {(n), (CONFIG_TPP_LINK_UART##n##_TX), (CONFIG_TPP_LINK_UART##n##_RX), \
     (CONFIG_TPP_LINK_UART##n##_BAUD)}

const tpp_board_uart tpp_board_uarts[] = {
#if CONFIG_TPP_LINK_UART0
    TPP_UART_ENTRY(0),
#endif
#if CONFIG_TPP_LINK_UART1
    TPP_UART_ENTRY(1),
#endif
#if CONFIG_TPP_LINK_UART2
    TPP_UART_ENTRY(2),
#endif
    {-1, -1, -1, 0u}, /* never used: the count says how many above are real */
};

const uint32_t tpp_board_uart_count = 0u
#if CONFIG_TPP_LINK_UART0
                                      + 1u
#endif
#if CONFIG_TPP_LINK_UART1
                                      + 1u
#endif
#if CONFIG_TPP_LINK_UART2
                                      + 1u
#endif
    ;
