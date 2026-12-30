// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/hw/esp-idf/watch.c
 * tpp_hw_pin_watch for the ESP32-S3: one edge interrupt of the GPIO driver (the shared
 * interrupt service of driver/gpio.h) for each watched pin.
 *
 * The interrupt does one thing: it reads the level of the pin and calls the post function
 * that tpp_hw_pin_watch was given. It calls no application code and takes no lock that a
 * task can hold for long: the three fields of a watch are copied inside a critical
 * section of a few instructions, which is how a watch can be replaced or stopped on one
 * core while the interrupt runs on the other. The function that gpio_isr_handler_add
 * takes is a plain C function in flash and the service is installed with no IRAM flag
 * (gpio_install_isr_service(0)), so the interrupt is one that "can be called if cache is
 * disabled" only with ESP_INTR_FLAG_IRAM (esp_hw_support/include/esp_intr_alloc.h:42):
 * without it, it is held off while the flash cache is off (a flash write) and no function
 * it calls has to be in IRAM. What happens to an edge that comes while the interrupt is
 * held off is a fact of the GPIO block that was not read: [assumed] it is latched and
 * seen afterwards; a board test (a flash write while a pin toggles) tells.
 *
 * Heap: ESP-IDF allocates the table of the service once, at the first watch
 * (gpio_install_isr_service, gpio.c:566, heap_caps_calloc), and the interrupt handle with
 * it. Nothing in this file allocates, and nothing is allocated again.
 * @ingroup fw_hw */
#include <stddef.h>
#include <stdint.h>

#include "driver/gpio.h"
#include "esp_err.h"
#include "freertos/FreeRTOS.h"

#include "internal.h"

/** What one pin's interrupt calls: the function, its argument and the number that goes
 * with it. A null post means no watch. */
typedef struct tpp_idf_watch {
    /// What the interrupt calls, or NULL when the pin is not watched.
    tpp_hw_post_fn post;
    void *ctx;     /**< The first argument of post. */
    uint32_t what; /**< The second argument of post. */
} tpp_idf_watch;

/** The watches, one for each pin. They are changed and copied only inside the critical
 * section of s_lock. */
static tpp_idf_watch s_watch[TPP_IDF_PINS];

/** Guards s_watch between a task and the interrupt, on one core or two (a spinlock that
 * also holds the local interrupts off). */
static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;

/** The interrupt of one watched pin, as gpio_isr_handler_add wants it: arg is the pin
 * number. Reads the level at the edge and calls post. @param arg the pin number */
static void watch_isr(void *arg) {
    const uint32_t pin = (uint32_t)(uintptr_t)arg;
    tpp_idf_watch copy;
    portENTER_CRITICAL_ISR(&s_lock);
    copy = s_watch[pin];
    portEXIT_CRITICAL_ISR(&s_lock);
    if (copy.post != NULL) {
        (void)copy.post(
            copy.ctx, copy.what,
            (uint32_t)(gpio_get_level((gpio_num_t)pin) != 0
                           ? 1
                           : 0)); /* a full queue is the post function's to count */
    }
}

/** Sets or clears the watch of pin under the lock. @param pin the pin @param post what
 * the interrupt calls, or NULL @param ctx its first argument @param what its second */
static void watch_set(uint32_t pin, tpp_hw_post_fn post, void *ctx, uint32_t what) {
    portENTER_CRITICAL(&s_lock);
    s_watch[pin].post = post;
    s_watch[pin].ctx = ctx;
    s_watch[pin].what = what;
    portEXIT_CRITICAL(&s_lock);
}

void tpp_idf_watch_stop(uint32_t pin) {
    if (pin >= TPP_IDF_PINS || s_watch[pin].post == NULL) {
        return; /* never watched: the interrupt service may not even exist */
    }
    const gpio_num_t num = (gpio_num_t)pin;
    (void)gpio_intr_disable(num);
    (void)gpio_set_intr_type(num, GPIO_INTR_DISABLE);
    (void)gpio_isr_handler_remove(
        num); /* the service exists: a watch was made through it */
    watch_set(pin, NULL, NULL, 0u);
}

/** The edge of the library as the GPIO driver names it; false for a value that is not one
 * of tpp_hw_edge. @param edge the edge @param type receives the type of the driver
 * @return 1, or 0 */
static int edge_type(tpp_hw_edge edge, gpio_int_type_t *type) {
    switch (edge) {
        case TPP_HW_EDGE_RISING:
            *type = GPIO_INTR_POSEDGE;
            return 1;
        case TPP_HW_EDGE_FALLING:
            *type = GPIO_INTR_NEGEDGE;
            return 1;
        case TPP_HW_EDGE_BOTH:
            *type = GPIO_INTR_ANYEDGE;
            return 1;
        case TPP_HW_EDGE_NONE:
        default:
            return 0;
    }
}

/**
 * tpp_hw_pin_watch on the ESP32-S3: the edge interrupt of the GPIO driver, one watch for
 * each input pin; a second call replaces the watch, TPP_HW_EDGE_NONE stops it, and a new
 * tpp_hw_pin_setup of the pin stops it too. The first watch installs ESP-IDF's interrupt
 * service (see the top of this file for what that allocates).
 */
int32_t tpp_hw_pin_watch(uint32_t pin, tpp_hw_edge edge, uint32_t what,
                         tpp_hw_post_fn post, void *ctx) {
    gpio_int_type_t type = GPIO_INTR_DISABLE;
    const int watching = edge_type(edge, &type);
    if (!tpp_idf_pin_valid(pin) || (!watching && edge != TPP_HW_EDGE_NONE) ||
        (watching && post == NULL)) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (!tpp_idf_pin_is_input(pin)) {
        return TPP_LINK_E_BAD_STATE;
    }
    if (!watching) {
        tpp_idf_watch_stop(pin);
        return TPP_LINK_OK;
    }
    const esp_err_t service = gpio_install_isr_service(
        0); /* the first watch makes the service; INVALID_STATE says it was made (by us or
               by another component) */
    if (service != ESP_OK && service != ESP_ERR_INVALID_STATE) {
        return TPP_LINK_E_IO;
    }
    const gpio_num_t num = (gpio_num_t)pin;
    (void)gpio_intr_disable(num); /* no interrupt while the new watch is put together */
    watch_set(pin, post, ctx, what);
    if (gpio_set_intr_type(num, type) != ESP_OK ||
        gpio_isr_handler_add(num, watch_isr, (void *)(uintptr_t)pin) !=
            ESP_OK) { /* the add enables the interrupt */
        tpp_idf_watch_stop(pin);
        return TPP_LINK_E_IO;
    }
    return TPP_LINK_OK;
}
