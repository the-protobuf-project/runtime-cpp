// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/hw/arduino/esp32.c
 * The calls of the chip's framework that the Arduino implementation of tpp/hw.h needs
 * (esp32.h says which and why). Read in arduino-esp32 4.0.0 and in the sources of
 * ESP-IDF 6.1.0; compiled for the ESP32-S3, never run on a board.
 *
 * Why the level goes through gpio_set_level: digitalWrite of this core
 * (cores/esp32/esp32-hal-gpio.c) does nothing for a pad that pinMode has not made a GPIO,
 * and pinMode(OUTPUT) drives whatever the output register holds. So "digitalWrite, then
 * pinMode", which is right on other cores, would show a wrong level here.
 * @ingroup fw_hw */
#include <stddef.h>
#include <stdint.h>

#include "driver/gpio.h"
#include "esp32-hal-periman.h" /* the core's peripheral manager: which peripheral has a pad */
#include "esp_adc/adc_cali_scheme.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_err.h"
#include "soc/soc_caps.h"

/* esp_wifi_types reach headers of ESP-IDF 6.1 whose inline functions trip
 * -Wsign-conversion of the warnings that hold this file (as in Link's board.c). */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wsign-conversion"
#include "esp_wifi.h"
#pragma GCC diagnostic pop

#include "esp32.h"
#include "internal.h"

_Static_assert(TPP_IDF_PINS == SOC_GPIO_PIN_COUNT,
               "the pin count of internal.h is the chip's");

int tpp_idf_pin_valid(uint32_t pin) {
    /* GPIO_IS_VALID_GPIO (hal/gpio_types.h) tests "gpio_num >= 0", so it is given an int.
     */
    return pin < TPP_IDF_PINS && GPIO_IS_VALID_GPIO((int)pin);
}

tpp_hw_arduino_use tpp_hw_arduino_pin_use(uint32_t pin) {
    switch (perimanGetPinBusType((uint8_t)pin)) {
        case ESP32_BUS_TYPE_GPIO:
            return TPP_HW_ARDUINO_GPIO;
        case ESP32_BUS_TYPE_LEDC:
            return TPP_HW_ARDUINO_PWM;
        case ESP32_BUS_TYPE_ADC_ONESHOT:
            return TPP_HW_ARDUINO_ADC;
        default:
            return TPP_HW_ARDUINO_OTHER;
    }
}

void tpp_hw_arduino_level(uint32_t pin, int32_t level) {
    (void)gpio_set_level((gpio_num_t)pin, level != 0 ? 1u : 0u);
}

int tpp_hw_arduino_hold(uint32_t pin) {
    return gpio_hold_en((gpio_num_t)pin) == ESP_OK;
}

void tpp_hw_arduino_release(uint32_t pin) {
    (void)gpio_hold_dis((gpio_num_t)pin);
}

int tpp_hw_arduino_interrupts(void) {
    const esp_err_t err = gpio_install_isr_service(
        0); /* INVALID_STATE: it was made before, by us or by the core */
    return err == ESP_OK || err == ESP_ERR_INVALID_STATE;
}

/* Weak: the name is there without Wi-Fi, as NULL, and does not pull Wi-Fi into the
 * program. */
#pragma weak esp_wifi_get_mode

int tpp_hw_arduino_adc_taken(uint32_t pin) {
    adc_unit_t unit;
    adc_channel_t channel;
    if (esp_wifi_get_mode == NULL ||
        adc_oneshot_io_to_channel((int)pin, &unit, &channel) != ESP_OK ||
        unit != ADC_UNIT_2) {
        return 0;
    }
    wifi_mode_t mode = WIFI_MODE_NULL;
    return esp_wifi_get_mode(&mode) == ESP_OK && mode != WIFI_MODE_NULL;
}

int tpp_hw_arduino_adc_calibrated(uint32_t pin) {
    adc_unit_t unit;
    adc_channel_t channel;
    if (adc_oneshot_io_to_channel((int)pin, &unit, &channel) != ESP_OK) {
        return 0;
    }
    const adc_cali_curve_fitting_config_t want = {.unit_id = unit,
                                                  .chan = channel,
                                                  .atten = ADC_ATTEN_DB_12,
                                                  .bitwidth = ADC_BITWIDTH_DEFAULT};
    adc_cali_handle_t made = NULL;
    if (adc_cali_create_scheme_curve_fitting(&want, &made) != ESP_OK) {
        return 0;
    }
    (void)adc_cali_delete_scheme_curve_fitting(made);
    return 1;
}
