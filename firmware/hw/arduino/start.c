/**
 * @file start.c
 * What must be done before the core of arduino-esp32 4.0.0 starts a sketch: nothing may erase the store, and nothing but Link may write to UART0.
 *
 * Both are done in verifyRollbackLater, a weak function that the core gives to a sketch and calls first in initArduino (cores/esp32/esp32-hal-misc.c), before it touches
 * the store. It answers false, as the core's own does, so the rest of the start is unchanged. A sketch cannot define that function too: the linker refuses it. A
 * build_opt.h flag would have been the other way in, but arduino-cli keeps the compiled core and does not compile it again when that file changes.
 *
 * The store. initArduino calls nvs_flash_init, and when NVS answers NO_FREE_PAGES or NEW_VERSION_FOUND it ERASES the whole partition: a device would lose its owner and
 * its settings without a word, and the next one to press the button would own it. store.c never erases. So this file asks NVS first, and when the answer is one of those
 * two it marks the partition read-only in the table that ESP-IDF keeps in memory (esp_partition.h, readonly), until the next start. esp_partition_erase_range then refuses,
 * and NVS opens a partition with no free page for reading: the owner and the settings are still read, each write answers IO, and the library counts it. After
 * NEW_VERSION_FOUND reads answer IO as well. A person who gives the values up erases the partition with the flash tool.
 *
 * The line. The libraries of this core are built with the console of ESP-IDF on UART0. Three things write there: the messages of ESP-IDF (esp_log), the ROM's own print
 * and printf. The first two now go only to the second channel of the ROM's print, which is closed until a sketch calls Serial.setDebugOutput(true): then it is the USB
 * port. printf goes nowhere: use Serial, which is the USB port in this build. What this cannot stop: the lines of the ROM and the bootloader before the program, and the
 * report of a panic, after which the chip restarts.
 */
#include <stdbool.h>
#include <stdio.h>

#include "esp_err.h"
#include "esp_log.h"
#include "esp_partition.h"
#include "esp_rom_sys.h"
#include "nvs_flash.h"
#include "sdkconfig.h"

#ifndef CONFIG_APP_ROLLBACK_ENABLE
#error "This core does not call verifyRollbackLater, so it could erase the owner and the settings of a device: this file was written for arduino-esp32 4.0.0"
#endif
#if CONFIG_TPP_LINK_UART0 && !ARDUINO_USB_CDC_ON_BOOT
#error "UART0 is the line of Link, so Serial must be the USB port: Tools, USB CDC On Boot, Enabled (board option CDCOnBoot=cdc)"
#endif

/** The hook of the core that this file fills; the core declares it only where it defines it. */
bool verifyRollbackLater(void);

/** Makes the partition of the store read-only until the next start when the core would erase it. */
static void keep_store(void) {
  const esp_err_t err = nvs_flash_init(); /* when it works, the core's own call finds it done and does nothing */
  if (err != ESP_ERR_NVS_NO_FREE_PAGES && err != ESP_ERR_NVS_NEW_VERSION_FOUND) {
    return;
  }
  const esp_partition_t *part = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_NVS, NULL); /* the one that the core would erase */
  if (part != NULL) {
    ((esp_partition_t *)(uintptr_t)part)->readonly = true; /* an entry of a list on the heap, made by ESP-IDF at the first look (esp_partition/partition.c) */
  }
}

/** Takes the console of ESP-IDF off UART0. */
static void free_line(void) {
  esp_rom_install_channel_putc(1, NULL);
  (void)esp_log_set_vprintf(esp_rom_vprintf);
  (void)freopen("/dev/null", "w", stdout); /* should it fail, the stream is closed, which is as silent */
  (void)freopen("/dev/null", "w", stderr);
}

bool verifyRollbackLater(void) {
#if CONFIG_TPP_LINK_UART0
  free_line();
#endif
  keep_store();
  return false;
}
