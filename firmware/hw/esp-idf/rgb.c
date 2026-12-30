// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/hw/esp-idf/rgb.c
 * tpp_hw_rgb_write for the ESP32-S3 over the RMT driver of ESP-IDF 6.1 (esp_driver_rmt):
 * one WS2812 pixel on one data pin, sent with a bytes encoder.
 *
 * Timing as in ESP-IDF's own example examples/peripherals/rmt/led_strip_simple_encoder,
 * at 10 MHz (one tick 0.1 us): a 0 is high 0.3 us then low 0.9 us, a 1 is high 0.9 us
 * then low 0.3 us, most significant bit first, bytes in the order green, red, blue. The
 * line then stays low (eot_level 0); the LED latches after it has been low for 280 us, so
 * the function waits 300 us after the end of the transfer and the next colour can follow
 * at once. A channel and an encoder are made at the first write for a pin (the driver
 * allocates then, our code does not) and kept; the chip has few transmitters
 * (SOC_RMT_TX_CANDIDATES_PER_GROUP), kChannels pins at most. The wait for the end of the
 * transfer is bounded by kWaitMs.
 * @ingroup fw_hw */
#include <stdbool.h>
#include <stdint.h>

#include "driver/rmt_encoder.h"
#include "driver/rmt_tx.h"
#include "esp_err.h"
#include "esp_rom_sys.h"
#include "soc/soc_caps.h"

#include "internal.h"

/** The most pins that carry an RGB LED at the same time (one transmitter each). */
#define kChannels 2u
/** The clock of the transmitter: one tick is 0.1 us. */
#define kResolutionHz 10000000u
/** The longest wait for the end of one transfer, in milliseconds (a pixel takes about 30
 * us). */
#define kWaitMs 50
/** The low time after the data that makes the LED latch, with a margin (the data sheet
 * says at least 280 us). */
#define kLatchUs 300u

/** What one pin with an RGB LED holds. */
typedef struct {
    uint32_t pin; /**< The data pin; only used when chan is not NULL. */
    /// The transmitter, enabled; NULL while the slot is free.
    rmt_channel_handle_t chan;
    rmt_encoder_handle_t enc; /**< Its bytes encoder. */
} slot_t;

/** The pins with an RGB LED, one for each transmitter. */
static slot_t s_slot[kChannels];

/** Sets up the transmitter of slot s for pin; 0 or a Link code. On a failure the slot
 * stays free and nothing is left allocated. @param s the slot @param pin the data pin
 * @return TPP_LINK_OK, or IO */
static int32_t open_slot(slot_t *s, uint32_t pin) {
    const rmt_tx_channel_config_t cfg = {
        .gpio_num = (gpio_num_t)pin,
        .clk_src = RMT_CLK_SRC_DEFAULT,
        .resolution_hz = kResolutionHz,
        .mem_block_symbols = 64,
        .trans_queue_depth = 1,
    };
    const rmt_bytes_encoder_config_t enc_cfg = {
        .bit0 = {.level0 = 1,
                 .duration0 = 3,
                 .level1 = 0,
                 .duration1 = 9}, /* T0H 0.3 us, T0L 0.9 us */
        .bit1 = {.level0 = 1,
                 .duration0 = 9,
                 .level1 = 0,
                 .duration1 = 3}, /* T1H 0.9 us, T1L 0.3 us */
        .flags = {.msb_first = 1},
    };
    rmt_channel_handle_t chan = NULL;
    rmt_encoder_handle_t enc = NULL;
    if (rmt_new_tx_channel(&cfg, &chan) != ESP_OK) {
        return TPP_LINK_E_IO;
    }
    if (rmt_new_bytes_encoder(&enc_cfg, &enc) != ESP_OK) {
        (void)rmt_del_channel(chan);
        return TPP_LINK_E_IO;
    }
    if (rmt_enable(chan) != ESP_OK) {
        (void)rmt_del_encoder(enc);
        (void)rmt_del_channel(chan);
        return TPP_LINK_E_IO;
    }
    s->pin = pin;
    s->enc = enc;
    s->chan = chan; /* last: the slot is in use from here */
    return TPP_LINK_OK;
}

/** The slot of pin, made at the first use; NULL with *err set when there is none.
 * @param pin the pin @param err receives why there is none
 * @return the slot, or NULL */
static slot_t *slot_of(uint32_t pin, int32_t *err) {
    slot_t *free_slot = NULL;
    for (uint32_t i = 0; i < kChannels; ++i) {
        if (s_slot[i].chan != NULL && s_slot[i].pin == pin) {
            return &s_slot[i];
        }
        if (s_slot[i].chan == NULL && free_slot == NULL) {
            free_slot = &s_slot[i];
        }
    }
    if (free_slot == NULL) {
        *err = TPP_LINK_E_BUSY;
        return NULL;
    }
    *err = open_slot(free_slot, pin);
    return *err == TPP_LINK_OK ? free_slot : NULL;
}

/** tpp_hw_rgb_write on the ESP32-S3: see tpp/hw.h. The pin's GPIO setup of Boot (an
 * output at the safe level) is replaced by the transmitter's routing at the first call.
 */
int32_t tpp_hw_rgb_write(uint8_t pin, uint8_t red, uint8_t green, uint8_t blue) {
    if (!tpp_idf_pin_valid(pin)) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    int32_t err = TPP_LINK_OK;
    slot_t *s = slot_of(pin, &err);
    if (s == NULL) {
        return err;
    }
    const uint8_t grb[3] = {green, red, blue};
    const rmt_transmit_config_t tx = {.loop_count = 0, .flags = {.eot_level = 0}};
    if (rmt_transmit(s->chan, s->enc, grb, sizeof grb, &tx) != ESP_OK) {
        return TPP_LINK_E_IO;
    }
    const esp_err_t done = rmt_tx_wait_all_done(s->chan, kWaitMs);
    if (done != ESP_OK) {
        return done == ESP_ERR_TIMEOUT ? TPP_LINK_E_WOULD_BLOCK : TPP_LINK_E_IO;
    }
    esp_rom_delay_us(kLatchUs);
    return TPP_LINK_OK;
}
