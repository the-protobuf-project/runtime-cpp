// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/hw/arduino/start.c
 * What must be done before the core of arduino-esp32 4.0.0 starts a sketch: nothing may
 * erase the store, and nothing but Link may write to UART0.
 *
 * Both are done in verifyRollbackLater, a weak function that the core gives to a sketch
 * and calls first in initArduino (cores/esp32/esp32-hal-misc.c), before it touches the
 * store. It answers false, as the core's own does, so the rest of the start is unchanged.
 * A sketch cannot define that function too: the linker refuses it. A build_opt.h flag
 * would have been the other way in, but arduino-cli keeps the compiled core and does not
 * compile it again when that file changes.
 *
 * The store. initArduino calls nvs_flash_init, and when NVS answers NO_FREE_PAGES or
 * NEW_VERSION_FOUND it ERASES the whole partition: a device would lose its owner and its
 * settings without a word, and the next one to press the button would own it. So this
 * file starts NVS first. A good or an empty partition starts, and the core's call then
 * finds it done. After any other answer two things hold until the next start:
 *  - The partition is read-only in the table that ESP-IDF keeps in memory
 * (esp_partition.h, readonly), so esp_partition_erase_range refuses. Any answer, because
 * the core asks again and may get another one.
 *  - store.c answers IO to every read and every write (tpp_hw_arduino_store_refused). The
 * core's second start can work on the read-only partition and still miss values: after a
 * power cut in a full partition NVS drops a page that it cannot repair, and reads
 * NOT_FOUND. The library takes that for "no owner", and an error for "unread". A
 * partition that stays full stays refused at each start: a person who gives the values up
 * erases it with the flash tool.
 *
 * The line. The libraries of this core are built with the console of ESP-IDF on UART0.
 * Three things write there: the messages of ESP-IDF (esp_log), the ROM's own print and
 * printf. The first two now go only to the second channel of the ROM's print, which is
 * closed until a sketch calls Serial.setDebugOutput(true): then it is the USB port.
 * printf goes nowhere: use Serial, which is the USB port in this build. What this cannot
 * stop: the lines of the ROM and the bootloader before the program, and the report of a
 * panic, after which the chip restarts.
 * @ingroup fw_hw */
#include <stdbool.h>
#include <stdio.h>

#include "esp_err.h"
#include "esp_log.h"
#include "esp_partition.h"
#include "esp_rom_sys.h"
#include "nvs_flash.h"
#include "sdkconfig.h"

#include "internal.h"

#ifndef CONFIG_APP_ROLLBACK_ENABLE
#error \
    "This core does not call verifyRollbackLater, so it could erase the owner and the settings of a device: this file was written for arduino-esp32 4.0.0"
#endif
#ifndef TPP_HW_ARDUINO
#error \
    "Without TPP_HW_ARDUINO (boards/esp32s3/arduino/libraries.txt) store.c does not ask this file and could say that a device has no owner"
#endif
#if CONFIG_TPP_LINK_UART0 && !ARDUINO_USB_CDC_ON_BOOT
#error \
    "UART0 is the line of Link, so Serial must be the USB port: Tools, USB CDC On Boot, Enabled (board option CDCOnBoot=cdc)"
#endif

/** The hook of the core that this file fills; the core declares it only where it defines
 * it. @return false, as the core's own does, so the rest of the start is unchanged */
bool verifyRollbackLater(void);

/** 1 after a start of the store that was not clean. */
static int s_refused;

/** What internal.h declares for the Arduino build only. @return s_refused */
int tpp_hw_arduino_store_refused(void) {
    return s_refused;
}

/** Starts the store; when that is not clean, refuses it and makes its partition read-only
 * until the next start. */
static void keep_store(void) {
    const esp_err_t err = nvs_flash_init(); /* when it works, the core's own call finds it
                                               done and does nothing */
    s_refused = err != ESP_OK;
    if (!s_refused) {
        return;
    }
    const esp_partition_t *part =
        esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_NVS,
                                 NULL); /* the one that the core would erase */
    if (part != NULL) {
        ((esp_partition_t *)(uintptr_t)part)->readonly =
            true; /* an entry of a list on the heap, made by ESP-IDF at the first look
                     (esp_partition/partition.c) */
    }
}

/** Takes the console of ESP-IDF off UART0. */
static void free_line(void) {
    esp_rom_install_channel_putc(1, NULL);
    (void)esp_log_set_vprintf(esp_rom_vprintf);
    (void)freopen("/dev/null", "w",
                  stdout); /* should it fail, the stream is closed, which is as silent */
    (void)freopen("/dev/null", "w", stderr);
}

bool verifyRollbackLater(void) {
#if CONFIG_TPP_LINK_UART0
    free_line();
#endif
    keep_store();
    return false;
}
