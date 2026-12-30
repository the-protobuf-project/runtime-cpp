// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/hw/esp-idf/pwm_math.h
 * The numbers of the PWM of the ESP32-S3 (pwm.c): one clock for all timers and the
 * resolution for a frequency. It includes no framework header, so a test on a computer
 * checks it against the rule of the driver.
 *
 * What ESP-IDF 6.1.0 says (read in esp_driver_ledc/src/ledc.c, esp_hal_ledc/esp32s3 and
 * soc/esp32s3/include/soc on a computer, not seen on a board):
 *  - All timers of the ESP32-S3 share one clock (there is no clock for each timer).
 * ledc_set_timer_div refuses a timer whose clock is another one than that of a timer in
 * use
 *    ("timer clock conflict"). LEDC_AUTO_CLK chooses by frequency, so two pins could end
 * in that refusal: this file fixes one clock.
 *  - The divider has 8 fraction bits: (clock * 256 + f * 2^bits / 2) / (f * 2^bits) must
 * be 256 to 0x3FFFF.
 *  - The timers have 14 bits, but at the maximum resolution a duty of 2^bits (a steady
 * high) is not reachable (the comment in ledc_channel_config). So 13 bits at most here.
 *  - The clocks are APB (80 MHz), XTAL (40 MHz) and RC_FAST (about 17.5 MHz, not exact).
 * With 13 bits APB reaches down to 9.54 Hz and XTAL to 4.77 Hz: no clock serves 1 Hz. APB
 * is the one that still has 10 bits at 40 kHz, so every part per thousand is a duty of
 * its own over the whole range; XTAL has 9 bits there. So the range is TPP_HW_PWM_MIN_HZ
 * (10) to TPP_HW_PWM_MAX_HZ (40000).
 * @ingroup fw_hw */
#ifndef TPP_HW_ESP_IDF_PWM_MATH_H_
#define TPP_HW_ESP_IDF_PWM_MATH_H_

#include <stdint.h>

/** The clock of all PWM timers in hertz: APB (pwm.c checks it against the framework). */
#define TPP_IDF_PWM_CLOCK_HZ 80000000u
/** The most bits of resolution that still have a steady high. */
#define TPP_IDF_PWM_MAX_BITS 13u

/** The resolution in bits for freq_hz (TPP_HW_PWM_MIN_HZ to TPP_HW_PWM_MAX_HZ): the most
 * whose divider is at least 1, at most TPP_IDF_PWM_MAX_BITS. @param freq_hz the frequency
 * @return the resolution */
static inline uint32_t tpp_idf_pwm_bits(uint32_t freq_hz) {
    uint32_t bits = TPP_IDF_PWM_MAX_BITS;
    while (bits > 1u && ((TPP_IDF_PWM_CLOCK_HZ / freq_hz) >> bits) == 0u) {
        --bits;
    }
    return bits;
}

/** The duty register value for permille (0 to 1000) at this resolution: 0 is a steady
 * low, 2^bits a steady high. @param permille the duty @param bits the resolution @return
 * the register value */
static inline uint32_t tpp_idf_pwm_duty(uint32_t permille, uint32_t bits) {
    return (permille << bits) / 1000u;
}

#endif /* TPP_HW_ESP_IDF_PWM_MATH_H_ */
