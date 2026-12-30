// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/include/tpp/hw.h
 * The hardware functions that a framework or the simulated chip gives to the firmware
 * library (layer 2 of the firmware design: one C header, the same on every board). A hw
 * implementation (hw/esp-idf, hw/sim, later hw/arduino, hw/pico, hw/zephyr) defines them;
 * nothing above it names a framework.
 *
 * Every function returns 0 (TPP_LINK_OK) or one of Link's negative codes (TPP_LINK_E_*,
 * tpp/link/codes.h): that header is the one thing hw takes from Link. A chip or a
 * framework that cannot do a function answers UNSUPPORTED. Time and the wait are not
 * here: they are Link's os layer (tpp_os_now_ms, tpp_os_signal_wait, tpp_os_signal_wake),
 * used unchanged.
 *
 * The analog group (tpp_hw_adc_read_mv, tpp_hw_pwm_setup, tpp_hw_pwm_write) is in
 * tpp/hw_analog.h.
 *
 * Build 1 has these groups: pins, the RGB LED, restart and reset reason, watchdog,
 * retained block. LATER GROUPS, named and not designed here: buses (tpp_hw_i2c_transfer,
 * tpp_hw_spi_transfer), sleep (tpp_hw_sleep_allow, tpp_hw_sleep_deep), the store
 * (tpp_hw_store_get, _put, _erase), random bytes, the identity area and the update group.
 * @ingroup fw_api */
#ifndef TPP_HW_H_
#define TPP_HW_H_

#include <stdint.h>

#include "tpp/link/codes.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The most bytes that tpp_hw_retained gives. */
#define TPP_HW_RETAINED_MAX 512u

/** How a pin is set up. */
typedef enum tpp_hw_pin_mode {
    TPP_HW_PIN_INPUT,            /**< An input with nothing pulling it. */
    TPP_HW_PIN_INPUT_PULL_UP,    /**< An input pulled to high when nothing drives it. */
    TPP_HW_PIN_INPUT_PULL_DOWN,  /**< An input pulled to low when nothing drives it. */
    TPP_HW_PIN_OUTPUT,           /**< An output that drives high and low. */
    TPP_HW_PIN_OUTPUT_OPEN_DRAIN /**< An output that pulls low and lets go for high. */
} tpp_hw_pin_mode;

/** Which change of an input tpp_hw_pin_watch reports. */
typedef enum tpp_hw_edge {
    TPP_HW_EDGE_NONE,    /**< No change: stops the watch of the pin. */
    TPP_HW_EDGE_RISING,  /**< From low to high. */
    TPP_HW_EDGE_FALLING, /**< From high to low. */
    TPP_HW_EDGE_BOTH     /**< Either. */
} tpp_hw_edge;

/** Why the chip started, as the chip's own register says. */
typedef enum tpp_hw_reset {
    TPP_HW_RESET_POWER_ON, /**< Power came on. */
    TPP_HW_RESET_PIN,      /**< The reset pin was pulled. */
    TPP_HW_RESET_SOFTWARE, /**< tpp_hw_restart, or the framework's own restart. */
    TPP_HW_RESET_WATCHDOG, /**< A watchdog expired. */
    TPP_HW_RESET_BROWNOUT, /**< The supply fell too low. */
    TPP_HW_RESET_WAKE,     /**< A wake from deep sleep. */
    TPP_HW_RESET_CRASH,    /**< A panic or a fault. */
    TPP_HW_RESET_UNKNOWN   /**< The chip does not say. */
} tpp_hw_reset;

/**
 * What an interrupt calls to hand a record to the runner: the hw implementation passes
 * back the ctx that tpp_hw_pin_watch was given, the what of the watch and one number (for
 * a pin, the level it has now). It must be safe in an interrupt and never blocks. OK, or
 * WOULD_BLOCK when the queue is full.
 */
typedef int32_t (*tpp_hw_post_fn)(void *ctx, uint32_t what, uint32_t value);

/**
 * Sets pin up in mode in one action. For an output, start_level (0 low, 1 high) is the
 level from this action on, so the pin never shows another
 * level; an input ignores start_level. INVALID_ARGUMENT when the chip has no such pin,
 the mode is not one of tpp_hw_pin_mode, or an output gets a
 * level that is neither 0 nor 1. UNSUPPORTED when the hardware cannot do the mode. Not
 from an interrupt.
 @param pin the pin number @param mode the mode @param start_level the level of an output
 from this action on, 0 or 1 @return TPP_LINK_OK, or an error code as above */
int32_t tpp_hw_pin_setup(uint32_t pin, tpp_hw_pin_mode mode, int32_t start_level);

/** Drives an output pin to level (0 or 1). INVALID_ARGUMENT for a pin the chip lacks or
 * another level; BAD_STATE when it is not an output yet. Interrupt-safe. @param pin the
 * pin number @param level the level, 0 or 1 @return TPP_LINK_OK, or an error code as
 * above */
int32_t tpp_hw_pin_write(uint32_t pin, int32_t level);

/** Reads the level of pin into *level (0 or 1; an output reads back what it drives).
 * INVALID_ARGUMENT for a pin the chip lacks or a NULL level. Interrupt-safe. @param pin
 * the pin number @param level receives the level, 0 or 1 @return TPP_LINK_OK, or an error
 * code as above */
int32_t tpp_hw_pin_read(uint32_t pin, int32_t *level);

/**
 * Makes each change of the input pin that edge names call post(ctx, what, level) from the
 interrupt, where level is the level read at the change. One watch
 * for each pin; a second call replaces it, and TPP_HW_EDGE_NONE stops it. The interrupt
 never calls application code. BAD_STATE when pin is not an
 * input yet; INVALID_ARGUMENT for a pin the chip lacks, an edge that is not listed, or a
 NULL post with an edge. Not from an interrupt.
 @param pin the pin number @param edge the edges to watch @param what the what of each
 record @param post called from the interrupt @param ctx passed to post @return
 TPP_LINK_OK, or an error code as above */
int32_t tpp_hw_pin_watch(uint32_t pin, tpp_hw_edge edge, uint32_t what,
                         tpp_hw_post_fn post, void *ctx);

/**
 * Restarts the chip: the next start has the reason TPP_HW_RESET_SOFTWARE. It does not
 return when it works. UNSUPPORTED when the chip cannot. Only the
 * simulated chip returns 0, after it has noted the request. Not from an interrupt.
 @return UNSUPPORTED when the chip cannot restart */
int32_t tpp_hw_restart(void);

/** Writes into *reason why the chip started this time. INVALID_ARGUMENT for a NULL. Not
 * from an interrupt. @param reason receives the reason @return TPP_LINK_OK, or an error
 * code as above */
int32_t tpp_hw_reset_reason(tpp_hw_reset *reason);

/**
 * Arms the watchdog, or arms it again with the new time: if tpp_hw_watchdog_feed is not
 called within timeout_ms the chip restarts with the reason
 * TPP_HW_RESET_WATCHDOG. timeout_ms 0 stops it. UNSUPPORTED when the chip cannot stop it
 (the runner then never waits long) or when it has none.
 * INVALID_ARGUMENT for a time the chip cannot count. Not from an interrupt.
 @param timeout_ms the time to the restart without a feed, in ms @return TPP_LINK_OK, or
 an error code as above */
int32_t tpp_hw_watchdog_start(uint32_t timeout_ms);

/** Starts the count again. BAD_STATE when the watchdog is not armed. Not from an
 * interrupt. @return TPP_LINK_OK, or an error code as above */
int32_t tpp_hw_watchdog_feed(void);

/**
 * Gives the retained block: *block points to *size bytes (at least 64, at most
 TPP_HW_RETAINED_MAX, aligned to 8) of memory that keeps its bytes through
 * a restart of any kind that the chip can, and through deep sleep. Its content after
 power on is undefined, and after a reset that the chip does not
 * say it keeps, undefined too: the library puts a check value in it and trusts only a
 block that passes. The same memory every time. UNSUPPORTED when the
 * chip has none. Not from an interrupt.
 @param block receives the block @param size receives its size @return TPP_LINK_OK, or an
 error code as above */
int32_t tpp_hw_retained(void **block, uint32_t *size);

/**
 * Shows one colour on the addressable RGB LED (WS2812 type) whose data line is on pin,
 and returns when the colour is sent and the LED has latched it. The
 * values are 0 (dark) to 255. The first call for a pin sets the transmitter up (the
 framework may allocate then; the library does not). The pin is the
 * data line only: a plain tpp_hw_pin_write cannot light such an LED. INVALID_ARGUMENT for
 a pin the chip lacks; UNSUPPORTED when the chip has no such
 * driver; IO when the transmitter cannot be set up or refuses; BUSY when no transmitter
 is left for one more pin; WOULD_BLOCK when the transfer does not end
 * within a bounded time. Not from an interrupt.
 @param pin the pin number @param red the light of red, 0 to 255 @param green the light of
 green, 0 to 255 @param blue the light of blue, 0 to 255 @return TPP_LINK_OK, or an error
 code as above */
int32_t tpp_hw_rgb_write(uint8_t pin, uint8_t red, uint8_t green, uint8_t blue);

#ifdef __cplusplus
}
#endif

#endif /* TPP_HW_H_ */
