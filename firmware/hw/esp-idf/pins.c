// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/hw/esp-idf/pins.c
 * tpp_hw_pin_setup, tpp_hw_pin_write and tpp_hw_pin_read for the ESP32-S3 over the GPIO
 * driver of ESP-IDF 6.1 (esp_driver_gpio, driver/gpio.h).
 *
 * What the chip does between reset and tpp_hw_pin_setup (the library calls it in Boot,
 * the first act of a device): nothing of ours runs, so a pad has the state that the chip
 * and the board give it. The datasheet facts are in docs/design/safety-and-faults.md part
 * 9 (read there, not here): most pads float, GPIO0 has a weak pull-up, GPIO45 and 46 a
 * weak pull-down, GPIO43 and 44 a weak pull-up, and at power-up some pads show a glitch
 * of about 60 microseconds. ESP-IDF's startup (from the ROM to app_main) takes 100 to 320
 * ms by the estimate of that part. So the safe state of anything that matters is the pull
 * resistor of the board, and this file only promises what it can: from tpp_hw_pin_setup
 * on, an output never shows another level than start_level.
 *
 * How that is done (driver/gpio.h and esp_driver_gpio/src/gpio.c of 6.1.0): the level
 * goes into the output register first (gpio_set_level writes GPIO_OUT, which drives
 * nothing while the pad is not an output), and only then gpio_set_direction routes the
 * simple GPIO output to the pad, enables the output and selects the GPIO function of the
 * pad (gpio_output_enable, gpio.c:226). The pull resistors are removed last, when the pad
 * already drives. Whether the first level on the pin is clean is a fact of the pad that
 * only a scope shows.
 * @ingroup fw_hw */
#include <stdbool.h>
#include <stdint.h>

#include "driver/gpio.h"
#include "esp_err.h"
#include "soc/soc_caps.h"

#include "internal.h"

_Static_assert(TPP_IDF_PINS == SOC_GPIO_PIN_COUNT,
               "the pin count of internal.h is the chip's");

/** What each pin was set up as (TPP_IDF_PIN_MODE); read with acquire and written with
 * release, because an interrupt may call tpp_hw_pin_write. */
static uint32_t s_mode[TPP_IDF_PINS];

int tpp_idf_pin_valid(uint32_t pin) {
    /* GPIO_IS_VALID_GPIO (hal/gpio_types.h) tests "gpio_num >= 0", so it is given an int.
     */
    return pin < TPP_IDF_PINS && GPIO_IS_VALID_GPIO((int)pin);
}

uint32_t tpp_idf_pin_mode(uint32_t pin) {
    return pin < TPP_IDF_PINS ? __atomic_load_n(&s_mode[pin], __ATOMIC_ACQUIRE)
                              : TPP_IDF_PIN_UNSET;
}

int tpp_idf_pin_is_input(uint32_t pin) {
    const uint32_t m = tpp_idf_pin_mode(pin);
    return m == TPP_IDF_PIN_MODE(TPP_HW_PIN_INPUT) ||
           m == TPP_IDF_PIN_MODE(TPP_HW_PIN_INPUT_PULL_UP) ||
           m == TPP_IDF_PIN_MODE(TPP_HW_PIN_INPUT_PULL_DOWN);
}

int tpp_idf_pin_is_output(uint32_t pin) {
    const uint32_t m = tpp_idf_pin_mode(pin);
    return m == TPP_IDF_PIN_MODE(TPP_HW_PIN_OUTPUT) ||
           m == TPP_IDF_PIN_MODE(TPP_HW_PIN_OUTPUT_OPEN_DRAIN);
}

/** Turns what an ESP-IDF call answered into a code of Link: ESP_OK is OK, a refused
 * argument is INVALID_ARGUMENT, anything else (which the checks before it should make
 * impossible) is IO. @param err the answer @return the code */
static int32_t result_of(esp_err_t err) {
    if (err == ESP_OK) {
        return TPP_LINK_OK;
    }
    return err == ESP_ERR_INVALID_ARG ? TPP_LINK_E_INVALID_ARGUMENT : TPP_LINK_E_IO;
}

/**
 * tpp_hw_pin_setup on the ESP32-S3. An output: the level into the output register, then
 * the direction (output with the input buffer on, push-pull or open drain), then the pull
 * resistors off. An input: the direction, then the pull. A number that is no pin (22 to
 * 25, above 48) is INVALID_ARGUMENT; the pins of the flash, the PSRAM, USB and Link's
 * UART exist and are accepted here: refusing them is the board's pin table
 * (boards/esp32s3/pins.yaml), checked above this layer. Every mode is supported.
 */
int32_t tpp_hw_pin_setup(uint32_t pin, tpp_hw_pin_mode mode, int32_t start_level) {
    gpio_mode_t direction = GPIO_MODE_INPUT;
    gpio_pull_mode_t pull = GPIO_FLOATING;
    bool output = false;
    switch (mode) {
        case TPP_HW_PIN_INPUT:
            break;
        case TPP_HW_PIN_INPUT_PULL_UP:
            pull = GPIO_PULLUP_ONLY;
            break;
        case TPP_HW_PIN_INPUT_PULL_DOWN:
            pull = GPIO_PULLDOWN_ONLY;
            break;
        case TPP_HW_PIN_OUTPUT:
            direction = GPIO_MODE_INPUT_OUTPUT; /* the input buffer stays on, so that
                                                   gpio_get_level reads back the pad
                                                   (gpio.h:135: "input and output") */
            output = true;
            break;
        case TPP_HW_PIN_OUTPUT_OPEN_DRAIN:
            direction =
                GPIO_MODE_INPUT_OUTPUT_OD; /* a high level lets go: the board needs a
                                              pull-up, as no internal one is kept */
            output = true;
            break;
        default:
            return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (!tpp_idf_pin_valid(pin) || (output && start_level != 0 && start_level != 1)) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    const gpio_num_t num = (gpio_num_t)pin;
    tpp_idf_watch_stop(pin); /* a new setup ends the watch of the old one */
    esp_err_t err = ESP_OK;
    if (output) {
        err = gpio_set_level(
            num,
            (uint32_t)start_level); /* the output register first: nothing is driven yet,
                                       or the pin goes straight to the new level */
        if (err == ESP_OK) {
            err = gpio_set_direction(num, direction);
        }
        if (err == ESP_OK) {
            err = gpio_set_pull_mode(
                num, GPIO_FLOATING); /* last: the pad drives already, so no level changes
                                        when the resistors go */
        }
    } else {
        err = gpio_set_direction(num, direction);
        if (err == ESP_OK) {
            err = gpio_set_pull_mode(num, pull);
        }
    }
    if (err == ESP_OK) {
        __atomic_store_n(&s_mode[pin], TPP_IDF_PIN_MODE(mode), __ATOMIC_RELEASE);
    }
    return result_of(err);
}

/** tpp_hw_pin_write on the ESP32-S3: gpio_set_level on a pin that tpp_hw_pin_setup made
 * an output (push-pull or open drain). Any task or interrupt. */
int32_t tpp_hw_pin_write(uint32_t pin, int32_t level) {
    if (!tpp_idf_pin_valid(pin) || (level != 0 && level != 1)) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (!tpp_idf_pin_is_output(pin)) {
        return TPP_LINK_E_BAD_STATE;
    }
    /* A register write (gpio_hal_set_level). The function sits in flash unless
     CONFIG_GPIO_CTRL_FUNC_IN_IRAM is set (gpio.h:120), which an interrupt that may run
     while the flash cache is off needs; the interrupt of tpp_hw_pin_watch is not one of
     those (see watch.c). */
    return result_of(gpio_set_level((gpio_num_t)pin, (uint32_t)level));
}

/** tpp_hw_pin_read on the ESP32-S3: gpio_get_level, which reads the pad (so an output
 * reads back what the pad shows, not only what was written). Any task or interrupt. */
int32_t tpp_hw_pin_read(uint32_t pin, int32_t *level) {
    if (!tpp_idf_pin_valid(pin) || level == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    /* gpio.h:135: a pad that is not set up for input reads 0. Every pin set up here has
     * its input buffer on, an output too. */
    *level = gpio_get_level((gpio_num_t)pin) != 0 ? 1 : 0;
    return TPP_LINK_OK;
}
