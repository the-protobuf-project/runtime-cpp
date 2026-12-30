// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/hw/esp-idf/pwm.c
 * tpp_hw_pwm_setup, tpp_hw_pwm_write and tpp_hw_pwm_stop for the ESP32-S3 over the LEDC
 * driver of ESP-IDF 6.1 (esp_driver_ledc, driver/ledc.h). Ran on a board with
 * examples/parts; no measurement at the pin is recorded.
 *
 * Each PWM pin has a timer and a channel of its own (slot i is timer i and channel i), so
 * every pin may have its own frequency: kSlots pins at most, the chip has four timers.
 * The timers share one clock, which is fixed here, and the resolution (10 to 13 bits)
 * follows from the frequency: pwm_math.h has the reasons. The duty runs from 0 to
 * 2**resolution, which ledc.h says is a steady high, so 0 and 1000 parts per thousand are
 * exact. A second setup of a pin with another frequency changes the timer first and the
 * duty after it, so for a moment the pad may show another duty (not at 0). The first
 * channel setup for a pin gets the start duty, so the pad shows no other duty from the
 * moment the LEDC drives it; the level of the GPIO output register that tpp_hw_pin_setup
 * wrote (the safe level) is what the pad shows before that.
 * @ingroup fw_hw */
#include <stdint.h>

#include "driver/ledc.h"
#include "esp_err.h"
#include "soc/soc.h"
#include "soc/soc_caps.h"

#include "internal.h"
#include "pwm_math.h"
#include "tpp/hw_analog.h"

/** The PWM pins at the same time: one for each of the four LEDC timers. */
#define kSlots 4u
_Static_assert(APB_CLK_FREQ == TPP_IDF_PWM_CLOCK_HZ,
               "the clock of pwm_math.h is the chip's");
_Static_assert(TPP_IDF_PWM_MAX_BITS < SOC_LEDC_TIMER_BIT_WIDTH,
               "a steady high needs one bit less than the most");

/** What one PWM pin holds. */
typedef struct {
    uint32_t pin;  /**< The pin; only used when used is set. */
    int used;      /**< The slot is in use. */
    uint32_t bits; /**< The resolution of its timer. */
} slot_t;

/** The PWM pins, at most kSlots. */
static slot_t s_slot[kSlots];

/** tpp_hw_pwm_setup on the ESP32-S3: see tpp/hw_analog.h. */
int32_t tpp_hw_pwm_setup(uint32_t pin, uint32_t freq_hz, uint32_t start_permille) {
    if (!tpp_idf_pin_valid(pin) || freq_hz < TPP_HW_PWM_MIN_HZ ||
        freq_hz > TPP_HW_PWM_MAX_HZ || start_permille > TPP_HW_PWM_FULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    uint32_t at = kSlots;
    for (uint32_t i = 0; i < kSlots; ++i) {
        if (s_slot[i].used && s_slot[i].pin == pin) {
            at = i;
            break;
        }
        if (!s_slot[i].used && at == kSlots) {
            at = i;
        }
    }
    if (at == kSlots) {
        return TPP_LINK_E_BUSY;
    }
    const uint32_t bits = tpp_idf_pwm_bits(freq_hz);
    const ledc_timer_config_t timer = {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .duty_resolution = (ledc_timer_bit_t)bits,
        .timer_num = (ledc_timer_t)at,
        .freq_hz = freq_hz,
        .clk_cfg = LEDC_USE_APB_CLK}; /* the same for all: another clock would be refused
                                         while a timer is in use */
    if (ledc_timer_config(&timer) != ESP_OK) {
        return TPP_LINK_E_IO;
    }
    const ledc_channel_config_t chan = {.gpio_num = (int)pin,
                                        .speed_mode = LEDC_LOW_SPEED_MODE,
                                        .channel = (ledc_channel_t)at,
                                        .timer_sel = (ledc_timer_t)at,
                                        .duty = tpp_idf_pwm_duty(start_permille, bits),
                                        .hpoint = 0};
    if (ledc_channel_config(&chan) != ESP_OK) {
        return TPP_LINK_E_IO;
    }
    s_slot[at].pin = pin;
    s_slot[at].used = 1;
    s_slot[at].bits = bits;
    return TPP_LINK_OK;
}

/** tpp_hw_pwm_write on the ESP32-S3: see tpp/hw_analog.h. */
int32_t tpp_hw_pwm_write(uint32_t pin, uint32_t permille) {
    if (!tpp_idf_pin_valid(pin) || permille > TPP_HW_PWM_FULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    for (uint32_t i = 0; i < kSlots; ++i) {
        if (s_slot[i].used && s_slot[i].pin == pin) {
            if (ledc_set_duty(LEDC_LOW_SPEED_MODE, (ledc_channel_t)i,
                              tpp_idf_pwm_duty(permille, s_slot[i].bits)) != ESP_OK) {
                return TPP_LINK_E_IO;
            }
            return ledc_update_duty(LEDC_LOW_SPEED_MODE, (ledc_channel_t)i) == ESP_OK
                       ? TPP_LINK_OK
                       : TPP_LINK_E_IO;
        }
    }
    return TPP_LINK_E_BAD_STATE;
}

/** tpp_hw_pwm_stop on the ESP32-S3: see tpp/hw_analog.h. ledc_stop switches the output
 * signal of the channel off; the pad is on the GPIO matrix's simple output or input by
 * then. */
int32_t tpp_hw_pwm_stop(uint32_t pin) {
    if (!tpp_idf_pin_valid(pin)) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    for (uint32_t i = 0; i < kSlots; ++i) {
        if (!s_slot[i].used || s_slot[i].pin != pin) {
            continue;
        }
        if (ledc_stop(LEDC_LOW_SPEED_MODE, (ledc_channel_t)i, 0) != ESP_OK) {
            return TPP_LINK_E_IO;
        }
        s_slot[i].used = 0;
        return TPP_LINK_OK;
    }
    return TPP_LINK_OK;
}
