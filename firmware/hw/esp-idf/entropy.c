// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/hw/esp-idf/entropy.c
 * Who feeds the random numbers of the ESP32-S3, which Link's nonce needs: the SAR ADC
 * from boot() on, until a radio does.
 *
 * esp_random is true random only with a radio or a started source, and Link's board code
 * refuses a nonce otherwise (board.h). The ADC source must be off while the ADC is read
 * and while a radio is on (bootloader_random.h of ESP-IDF). So there are three states:
 * nobody, the ADC, a radio. Every reading asks for a pause; the resume after it turns the
 * source on again only when the ADC is the one that feeds. Only a radio that did not
 * start gives the task back to the ADC.
 * @ingroup fw_hw */
#include "board.h" /* tpp_board_entropy_enable and _disable: Link's board code (component tpp_link) */
#include "internal.h"
#include "tpp/hw_radio.h"

/** Who feeds the random numbers. */
typedef enum {
    FEEDS_NOBODY, /**< Nothing feeds them. */
    FEEDS_ADC,    /**< The ADC feeds them. */
    FEEDS_RADIO   /**< A radio feeds them. */
} feeds_t;

/** The state. Only the task of the runner uses it. */
static feeds_t s_feeds = FEEDS_NOBODY;
/** Who fed them before the radio was announced. */
static feeds_t s_before = FEEDS_NOBODY;

void tpp_idf_entropy_start(void) {
    if (s_feeds == FEEDS_NOBODY) {
        s_feeds = FEEDS_ADC;
        tpp_board_entropy_enable();
    }
}

void tpp_idf_entropy_pause(void) {
    tpp_board_entropy_disable(); /* does nothing when it is not on */
}

void tpp_idf_entropy_resume(void) {
    if (s_feeds == FEEDS_ADC) {
        tpp_board_entropy_enable();
    }
}

/** tpp_hw_radio_starts on the ESP32-S3: see tpp/hw_radio.h. */
void tpp_hw_radio_starts(void) {
    if (s_feeds != FEEDS_RADIO) {
        s_before = s_feeds;
    }
    s_feeds = FEEDS_RADIO;
    tpp_board_entropy_disable();
}

/** tpp_hw_radio_failed on the ESP32-S3: see tpp/hw_radio.h. */
void tpp_hw_radio_failed(void) {
    if (s_feeds == FEEDS_RADIO) {
        s_feeds = s_before;
        tpp_idf_entropy_resume();
    }
}
