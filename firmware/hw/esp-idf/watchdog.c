// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/hw/esp-idf/watchdog.c
 * tpp_hw_watchdog_start and tpp_hw_watchdog_feed for the ESP32-S3: the RTC watchdog
 * (RWDT), driven through the watchdog HAL of ESP-IDF 6.1 (hal/wdt_hal.h).
 *
 * Why the RWDT and not the task watchdog (esp_task_wdt.h). The runner arms the watchdog
 * for each pass and stops it before each wait (safety-and-faults.md part 11), so the
 * mechanism must start, re-arm, feed and stop cheaply and often, must restart the chip
 * when the runner task hangs, and must not change anything for other code:
 *  - The task watchdog is shared. esp_task_wdt_reconfigure (task_wdt.c:557) sets the
 * timeout and the panic flag for the idle tasks too and there is no call that reads the
 * old values back; subscribing allocates (add_entry, task_wdt.c:174, calloc) at each
 * pass; it is stopped only by unsubscribing; and where it runs on an esp_timer
 *    (CONFIG_ESP_TASK_WDT_USE_ESP_TIMER, esp_system/Kconfig:307) it is software, which a
 * hang with interrupts off does not trip.
 *  - The RWDT is the chip's own: it counts in the RTC domain, needs no task and no
 * interrupt, resets the system when stage 0 runs out, and can be disabled with one call
 * (wdt_hal_disable). ESP-IDF's startup disables it before app_main
 * (esp_system/startup_funcs.c:133 init_disable_rtc_wdt, unless
 *    CONFIG_BOOTLOADER_WDT_DISABLE_IN_USER_CODE), the sleep code leaves it alone when it
 * is enabled by the application (sleep_modes.c:1306), and the panic handler feeds it
 *    (panic.c:260-263) and the restart code (esp_restart_noos) rewrites it for its own 1
 * s: none of them needs it off. The price: it is not the task watchdog, so there is no
 *    backtrace on expiry (the chip just restarts), and the application must not use the
 * RWDT for anything else.
 *
 * The expiry restarts the chip with the stage action "reset system" (hal/wdt_types.h: the
 * CPU and all peripherals; the RTC domain is not reset, so the retained block of
 * retained.c is kept). esp_reset_reason then says ESP_RST_WDT (reset_reason.c:
 * RESET_REASON_CORE_RTC_WDT), which chip.c maps to TPP_HW_RESET_WATCHDOG. Stage 1 is off:
 * the RWDT stays enabled across that reset and ESP-IDF's startup disables it again; a
 * second stage that resets the RTC domain too would risk the retained block.
 *
 * What the time is. The RWDT counts ticks of the RTC slow clock; rtc_clk_slow_freq_get_hz
 * (soc/rtc.h:350) is "approximate" (about 150000 Hz for the internal RC oscillator in the
 * header, SOC_CLK_RC_SLOW_FREQ_APPROX 136000 in clk_tree_defs.h:40, which is what the S3
 * uses), so a time is only as exact as that oscillator, which was not measured: a board
 * test says how far 8000 ms is from 8 s. Stage 0 has an eFuse multiplier (rwdt_ll.h:105:
 * WDT_DELAY_SEL); it is read and undone here. One thread (the runner's task) calls start
 * and feed; neither is for an interrupt.
 * @ingroup fw_hw */
#include <stdbool.h>
#include <stdint.h>

/* The inline functions of these HAL headers (rwdt_ll.h, mwdt_ll.h, efuse_ll.h of
   ESP-IDF 6.1.0) trip -Wconversion and -Wsign-conversion of the warnings that hold this
   file; only the headers are let off, as link/platforms/boards/esp32s3/board.c does for
   esp_wifi.h. */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wconversion"
#pragma GCC diagnostic ignored "-Wsign-conversion"
#include "hal/efuse_ll.h"
#include "hal/wdt_hal.h"
#pragma GCC diagnostic pop
#include "soc/rtc.h"

#include "tpp/hw.h"

/** The HAL context of the RWDT, made at the first start. */
static wdt_hal_context_t s_rwdt;

/** True after wdt_hal_init has run once on s_rwdt (it disables all four stages, so it
 * must not run again while the watchdog is armed). */
static bool s_ready;

/** True between a start with a time and the next stop: what tpp_hw_watchdog_feed asks. */
static bool s_armed;

/** How many ticks of the RTC slow clock make ms milliseconds, with the eFuse multiplier
 * of stage 0 taken out; false when the count does not fit the register (or ms is 0).
 * @param ms the time @param ticks receives the ticks @return true when it fits */
static bool ticks_of(uint32_t ms, uint32_t *ticks) {
    const uint64_t slow_hz = rtc_clk_slow_freq_get_hz();
    const uint64_t raw = (uint64_t)ms * slow_hz / 1000u;
    const uint64_t scaled =
        raw >>
        efuse_ll_get_wdt_delay_sel(); /* rwdt_ll_config_stage writes ticks / 2 and the
                                         chip multiplies stage 0 by 2 << WDT_DELAY_SEL */
    if (ms == 0u || scaled < 2u || scaled > UINT32_MAX) {
        return false;
    }
    *ticks = (uint32_t)scaled;
    return true;
}

/**
 * tpp_hw_watchdog_start on the ESP32-S3: arms the RWDT with stage 0 = timeout_ms (reset
 * the system), or re-arms it with a new time (the count starts from zero); 0 stops it,
 * which this chip can do, so UNSUPPORTED is never answered. INVALID_ARGUMENT when the
 * time does not fit the 32-bit register (about 8 hours at 150 kHz).
 */
int32_t tpp_hw_watchdog_start(uint32_t timeout_ms) {
    if (timeout_ms == 0u) { /* stop */
        if (s_ready) {
            wdt_hal_write_protect_disable(&s_rwdt);
            wdt_hal_disable(&s_rwdt);
            wdt_hal_write_protect_enable(&s_rwdt);
        }
        s_armed = false;
        return TPP_LINK_OK;
    }
    uint32_t ticks = 0u;
    if (!ticks_of(timeout_ms, &ticks)) {
        return TPP_LINK_E_INVALID_ARGUMENT;
    }
    if (!s_ready) {
        wdt_hal_init(
            &s_rwdt, WDT_RWDT, 0u,
            false); /* all stages off, no interrupt; "reset enable" bits and the reset
                       signal length at their defaults (wdt_hal_iram.c:32-62) */
        s_ready = true;
    }
    wdt_hal_write_protect_disable(&s_rwdt);
    wdt_hal_disable(&s_rwdt);
    wdt_hal_config_stage(&s_rwdt, WDT_STAGE0, ticks, WDT_STAGE_ACTION_RESET_SYSTEM);
    wdt_hal_enable(&s_rwdt); /* feeds first, then enables: the count starts from zero */
    wdt_hal_write_protect_enable(&s_rwdt);
    s_armed = true;
    return TPP_LINK_OK;
}

/** tpp_hw_watchdog_feed on the ESP32-S3: wdt_hal_feed on the RWDT, which starts the count
 * again from stage 0. BAD_STATE when it is not armed. */
int32_t tpp_hw_watchdog_feed(void) {
    if (!s_armed) {
        return TPP_LINK_E_BAD_STATE;
    }
    wdt_hal_write_protect_disable(&s_rwdt);
    wdt_hal_feed(&s_rwdt);
    wdt_hal_write_protect_enable(&s_rwdt);
    return TPP_LINK_OK;
}
