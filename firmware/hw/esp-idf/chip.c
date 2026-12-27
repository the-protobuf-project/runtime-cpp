/**
 * @file chip.c
 * tpp_hw_restart and tpp_hw_reset_reason for the ESP32-S3: esp_restart and esp_reset_reason of ESP-IDF 6.1 (esp_system.h).
 *
 * What a restart does to the pads (read in esp_system/port/soc/esp32s3/system_internal.c, esp_restart_noos): after the shutdown handlers, it stops the other core,
 * resets the radio, timer, SPI0/1, UART, MCPWM, DMA and crypto blocks (esp_system_reset_modules_on_exit) and then resets the two CPUs with esp_rom_software_reset_cpu
 * (system_internal.c:153-170). It does not reset the digital system, so the GPIO matrix and the output registers are not reset by it: [assumed from that code, not seen on
 * a board] a pad that drives a level keeps driving it until the ROM, the bootloader or the application changes it. esp_system.h:76 says the same in words: "Peripherals
 * (except for Wi-Fi, BT, UART0, SPI1, and legacy timers) are not reset". A watchdog restart of this implementation (watchdog.c) is a different one: its stage action is
 * "reset the main system ... all peripherals" (hal/wdt_types.h), so the pads go back to the reset state of the chip, and only the pull resistor of the board holds them.
 */
#include <stdint.h>

#include "esp_system.h"
#include "sdkconfig.h"

#include "board.h" /* tpp_board_entropy_enable: Link's board code (component tpp_link) */

#include "tpp/hw.h"

/** tpp_hw_restart on the ESP32-S3: esp_restart. It runs the shutdown handlers of the application, then restarts both CPUs, and does not return. */
int32_t tpp_hw_restart(void) {
  esp_restart(); /* esp_system.h:79: never returns; the next start has the reason ESP_RST_SW unless a panic hint is set, which we do not set */
}

/**
 * Maps every value of esp_reset_reason_t (esp_system.h:24-41) to a reason of the library.
 * The S3's own reset_reason.c (esp_system/port/soc/esp32s3/reset_reason.c) can answer only some of them: POWERON, SW, PANIC and INT_WDT, TASK_WDT, WDT, DEEPSLEEP,
 * BROWNOUT, USB and UNKNOWN. That file has no case for a reset by the EN pin, so this chip does not report one: [assumed] the ROM gives
 * RESET_REASON_CHIP_POWER_ON for it, as the other ESP32 chips do (esp_system.h:27 says ESP_RST_EXT is "not applicable for ESP32"), and a board test tells. So
 * TPP_HW_RESET_PIN comes from here only for the USB, JTAG and SDIO resets below; the library treats PIN and POWER_ON alike (a clean start).
 * An outside party that asked for the reset (the USB bridge, a debugger, an SDIO host) is a PIN: nothing of ours failed. A fault of the chip (a lock-up, a failed
 * eFuse read) is a CRASH. A power glitch is a BROWNOUT, the same supply problem.
 */
static tpp_hw_reset map_reason(esp_reset_reason_t reason) {
  switch (reason) {
    case ESP_RST_POWERON:
      return TPP_HW_RESET_POWER_ON;
    case ESP_RST_EXT:
    case ESP_RST_SDIO:
    case ESP_RST_USB:
    case ESP_RST_JTAG:
      return TPP_HW_RESET_PIN;
    case ESP_RST_SW:
      return TPP_HW_RESET_SOFTWARE;
    case ESP_RST_PANIC:
    case ESP_RST_EFUSE:
    case ESP_RST_CPU_LOCKUP:
      return TPP_HW_RESET_CRASH;
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT:
      return TPP_HW_RESET_WATCHDOG;
    case ESP_RST_DEEPSLEEP:
      return TPP_HW_RESET_WAKE;
    case ESP_RST_BROWNOUT:
    case ESP_RST_PWR_GLITCH:
      return TPP_HW_RESET_BROWNOUT;
    case ESP_RST_UNKNOWN:
    default:
      return TPP_HW_RESET_UNKNOWN;
  }
}

/**
 * Link's nonce on this chip: esp_random is true random only with a radio or a started entropy source, and Link's board code refuses a nonce otherwise (board.h).
 * The runner's boot() reads the reset reason first thing, before any link is opened, from the runner's one task, so the source is started here, once: the SAR ADC source
 * (tpp_board_entropy_enable) for a program with no radio. It is skipped with Kconfig TPP_FW_ENTROPY_ADC off. A program that later starts Wi-Fi or Bluetooth, or uses the
 * ADC or I2S, must call tpp_board_entropy_disable() first (board.h); the radio then feeds the generator. Not from an interrupt.
 */
static void entropy_once(void) {
#if CONFIG_TPP_FW_ENTROPY_ADC
  static int done;
  if (!done) {
    done = 1;
    tpp_board_entropy_enable();
  }
#endif
}

/** tpp_hw_reset_reason on the ESP32-S3: esp_reset_reason through map_reason, and the first call also starts the entropy source (entropy_once). Task of the runner. */
int32_t tpp_hw_reset_reason(tpp_hw_reset *reason) {
  if (reason == NULL) {
    return TPP_LINK_E_INVALID_ARGUMENT;
  }
  entropy_once();
  *reason = map_reason(esp_reset_reason()); /* the answer is made once at start (reset_reason.c: esp_reset_reason_init) and kept: any number of calls give the same */
  return TPP_LINK_OK;
}
