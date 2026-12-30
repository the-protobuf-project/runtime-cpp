<!-- SPDX-FileCopyrightText: 2026 The Protobuf Project authors -->
<!-- SPDX-License-Identifier: Apache-2.0 -->
# boards/esp32s3

**The firmware library for the ESP32-S3 with ESP-IDF: one component, `tpp_firmware`, the ESP-IDF implementation of `tpp/hw.h`, and the pin table of the board.**

> **Status: draft.** Compiled and linked against ESP-IDF 6.1.0 for the ESP32-S3 (an image of the library, Link's serial driver and a small program that calls every `tpp_hw_*`
> function once). Parts of it have run on one board ([the list](../../README.md#what-ran-on-a-board)). The questions at the end are still open: every statement about what the chip does is read from the headers and sources of ESP-IDF, or taken from the design notes,
> and is marked so. The list of what only a board can tell is at the end.

## What is here

| File | What |
| --- | --- |
| `tpp_firmware/CMakeLists.txt` | The ESP-IDF component, written like Link's `tpp_link`: the library of `firmware/src`, the hw implementation of `firmware/hw/esp-idf`, the headers of `firmware/include`. |
| `tpp_firmware/Kconfig` | One option, `TPP_FW_RETAINED_BYTES` (64 to 512, 512 by default): the size of the retained block. |
| `pins.yaml` | The pin table of the board (`safety-and-faults.md` part 9): which GPIO exist, which a wiring may use, which are refused and why, the reset pulls, ADC, PWM and wake. |

The hw implementation is in `../../hw/esp-idf/` (no file over 250 lines): `pins.c`, `watch.c`, `chip.c`, `watchdog.c`, `retained.c`, `rgb.c`, `analog.c`, `pwm.c`, `store.c`, `internal.h` and `pwm_math.h`.

## Use it in a project

The component sits on Link's, so a project adds **both** to `EXTRA_COMPONENT_DIRS`, before `project()`, in its top-level `CMakeLists.txt` (the paths are of the repository, runtime-cpp):

```cmake
cmake_minimum_required(VERSION 3.16)
list(APPEND EXTRA_COMPONENT_DIRS
     "<repository>/link/platforms/boards/esp32s3/tpp_link"
     "<repository>/firmware/boards/esp32s3/tpp_firmware")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(my_device)
```

and the component that includes `tpp/firmware.hpp` (or `tpp/hw.h`) lists it:

```cmake
idf_component_register(SRCS "main.cpp" REQUIRES tpp_firmware tpp_link)
```

Needs ESP-IDF 6.1 (6.1.0 was used), the ESP32-S3 target (`CONFIG_IDF_TARGET="esp32s3"`), and C++20 for the library (the component asks for it; ESP-IDF 6.1 compiles C++ as gnu++26, which stays).
No `sdkconfig` setting is needed for the hw implementation: it uses no task watchdog, so `CONFIG_ESP_TASK_WDT_PANIC` does not matter to it. The warnings of the repository (`-Wall -Wextra
-Wpedantic -Wconversion -Wshadow`, and ESP-IDF's five `-Wno-error=` turned back to errors) are errors on the sources of this component only, as Link's are on its own.

## Which UART Link uses, and where the console goes

- **Two choices, one per project (sdkconfig).** Default: Link on **UART1** (`"uart1"`, **TX GPIO17, RX GPIO18**, 115200 bit/s; `TPP_LINK_UART1_*` of `tpp_link`), console on UART0 (**TX GPIO43, RX GPIO44**,
  `CONFIG_ESP_CONSOLE_UART_DEFAULT`); Link then needs its own two wires. The one-cable choice for a board with a USB-serial bridge on GPIO43/44: Link on **UART0** (`"uart0"`, enable the UART0 entry in the Kconfig of
  `tpp_link`) and the console on USB Serial/JTAG (`CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG`), so the two never share a UART. Change pins with `idf.py menuconfig` ("Link"); the pin table follows (`pins.yaml`, group `link_uart`).
- GPIO19 and 20 are the USB pins: refused, whichever console you choose.

## What each function does here

| `tpp_hw_` | ESP-IDF | Notes |
| --- | --- | --- |
| `pin_setup` | `gpio_set_level`, then `gpio_set_direction`, then `gpio_set_pull_mode` | An output gets its level before it drives (see the top of `pins.c`); the input buffer stays on so an output reads back. Open drain is supported. |
| `pin_write`, `pin_read` | `gpio_set_level`, `gpio_get_level` | Both are fine from an interrupt unless the interrupt runs while the flash cache is off: then set `CONFIG_GPIO_CTRL_FUNC_IN_IRAM`. |
| `pin_watch` | GPIO interrupt service, `gpio_isr_handler_add` | The interrupt reads the level and calls `post`; nothing else. ESP-IDF allocates its table once, at the first watch. |
| `restart` | `esp_restart` | Never returns. |
| `reset_reason` | `esp_reset_reason` | Every value of `esp_reset_reason_t` is mapped (`chip.c`). |
| `watchdog_start`, `_feed` | the RTC watchdog (RWDT), `hal/wdt_hal.h` | Stage 0 resets the system. It can be stopped, so `UNSUPPORTED` is never answered. Why not the task watchdog: `watchdog.c`. |
| `pwm_setup`, `pwm_write` | LEDC, one timer and one channel for each pin | Every timer runs from the APB clock, because the chip has one clock for all of them. 10 Hz to 40 kHz with 10 to 13 bits (`pwm_math.h`). |
| `retained` | a `RTC_NOINIT_ATTR` array | 512 bytes of RTC memory, 8-aligned, never cleared by startup (`retained.c`). |

## To try on a board (nothing below was measured yet)

- **pin_setup:** a scope on an output that starts high and one that starts low, from reset to the first level: the glitch at power-up and at a restart; GPIO with function JTAG or UART at reset (39 to 44).
- **pin_watch:** the post is called on each edge, at the level the pin has; bounce; an edge while a flash write holds the interrupt off; a replace and a stop while the pin toggles on the other core.
- **reset_reason:** after power-on, the EN pin (expected: reported as a power-on), `tpp_hw_restart`, a panic, an interrupt watchdog, the RWDT of this implementation (expected: WATCHDOG), a brown-out, a deep-sleep wake.
- **watchdog:** how far 8000 ms is from 8 s (the RC oscillator); what one start, feed and stop cost (the runner does a start and a stop in every pass and a feed in each of its steps: RTC registers are slow to write); a hang of the runner task with interrupts off; the pads and the retained block after the restart; arm and stop many times a second.
- **retained:** the block after each reset reason above, and after deep sleep; after a brown-out; the first 16 bytes after power-on (garbage: the library must call it a clean start).
- **a panic while a command drives a pin:** does the pad stay driven through the restart, and does `boot()` put it at its safe level (bytes 44 to 63 of the retained block)? After a panic, an interrupt watchdog and the RWDT.
- **pwm:** the frequency and the duty at 10 Hz, 1 kHz, 20 kHz and 40 kHz, two pins with different frequencies at once, and 0 and 1000 as steady levels.
- **pins.yaml:** every row marked `published` or `assumed` against the datasheet of the module, and the reset pull of each pin.
