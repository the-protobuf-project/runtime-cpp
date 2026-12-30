// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/hw/esp-idf/retained.c
 * tpp_hw_retained for the ESP32-S3: a block of RTC memory that ESP-IDF's startup does not
 * clear.
 *
 * What the headers and the linker script of ESP-IDF 6.1 say (read here):
 *  - RTC_NOINIT_ATTR (esp_common/include/esp_attr.h:101-104): "Any variable marked with
 * this attribute will keep its value after restart or during a deep sleep / wake cycle."
 * The variable goes to the section .rtc_noinit, which is NOLOAD: nothing is loaded into
 * it and nothing zeroes it (esp_system/ld/esp32s3/sections.ld.in:97).
 *  - Startup clears only the section .rtc.bss, and only when the reset is not a wake from
 * deep sleep (esp_system/port/cpu_start.c:473-477); .rtc_noinit lies after _rtc_bss_end,
 * outside that range. So a software restart (esp_restart), a panic, a watchdog restart
 * (of any watchdog) and a deep sleep wake keep the bytes, as far as the software goes.
 * The block is put in RTC slow memory, or in RTC fast memory when
 * CONFIG_ESP32S3_RTCDATA_IN_FAST_MEM is set (sections.ld.in:106, memory.ld.in:190-194).
 *  - Deep sleep keeps RTC slow memory powered when the program has any data in it
 * (sleep_modes.c:2882, where _rtc_slow_length spans .rtc_noinit: sections.ld.in:147-149);
 * RTC fast memory is always kept on (sleep_modes.c:2893-2898). An application that powers
 * a domain off with esp_sleep_pd_config loses the block.
 *  - After a power-on the content is whatever the RAM holds: undefined. After a brownout
 * it is uncertain too. The library puts a magic number and a check value in the block and
 * trusts only a block that passes (src/retained.cpp), so neither case needs a decision
 * here. Not known from the headers, and left for a board: whether the silicon keeps the
 * bytes through the reset that a brownout or the "reset RTC" stage action (the panic
 * path) gives. The design note (safety-and-faults.md part 11) cites reports of ESP-IDF
 * users that say they do survive software, panic and watchdog resets; that was not read.
 * The size is CONFIG_TPP_FW_RETAINED_BYTES (Kconfig of the component, 64 to 512, a
 * multiple of 8, 512 by default); with no Kconfig it is 512.
 * @ingroup fw_hw */
#include <stdint.h>

#include "esp_attr.h"

#include "tpp/hw.h"

#ifdef CONFIG_TPP_FW_RETAINED_BYTES
/** The size of the retained block in bytes: the value of the Kconfig symbol. */
#define TPP_IDF_RETAINED_BYTES CONFIG_TPP_FW_RETAINED_BYTES
#else
/** The size of the retained block in bytes when there is no Kconfig: the most hw.h gives.
 */
#define TPP_IDF_RETAINED_BYTES TPP_HW_RETAINED_MAX
#endif

_Static_assert(TPP_IDF_RETAINED_BYTES >= 64u &&
                   TPP_IDF_RETAINED_BYTES <= TPP_HW_RETAINED_MAX &&
                   TPP_IDF_RETAINED_BYTES % 8u == 0u,
               "hw.h: 64 to TPP_HW_RETAINED_MAX bytes, a multiple of 8");

/** The block. A uint64_t array is 8-aligned, which hw.h asks for; it has no initial value
 * (NOLOAD) and is never written by this file. */
static RTC_NOINIT_ATTR uint64_t s_block[TPP_IDF_RETAINED_BYTES / 8u];

/** tpp_hw_retained on the ESP32-S3: the one static block of RTC memory, always the same
 * address, TPP_IDF_RETAINED_BYTES bytes, 8-aligned. */
int32_t tpp_hw_retained(void **block, uint32_t *size) {
    if (block == NULL || size == NULL) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    *block = s_block;
    *size = TPP_IDF_RETAINED_BYTES;
    return TPP_LINK_OK;
}
