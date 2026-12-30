<!-- SPDX-FileCopyrightText: 2026 The Protobuf Project authors -->
<!-- SPDX-License-Identifier: Apache-2.0 -->
# Add a board

How to port the platform layer of Link to a board that is not here yet. It is for someone who has a fourth board and wants the application source of
[`link/examples/thermometer`](../examples/thermometer/device.hpp) to run on it unchanged.

> **Status: draft.** Four boards have a folder: `host` (a computer), `esp32s3`, `pico2w` and `nrf52840dk`. Only the `esp32s3` has run anything on hardware: Bluetooth, serial over its USB socket and UDP over Wi-Fi. The other
> two boards compile and link; what else ran is on a computer and in QEMU. The [table](#what-was-verified) says which.

## The three parts

Each layer knows only the one below it. The platform layer is three independent parts, so a new board is mostly files. The core, the conn layer
([`drivers/conn`](../drivers/conn)) and the drivers ([`udp`](../drivers/udp), [`serial`](../drivers/serial), [`bluetooth`](../drivers/bluetooth)) do not change.

| Part | Folder | What it is |
| --- | --- | --- |
| OS port | [`os`](os) | A clock and a signal, nothing else. One source per OS, chosen by the build. |
| Stack port | [`stacks`](stacks) | The one small interface between a driver and a vendor library: sockets, UART or Bluetooth. |
| Board | [`boards`](boards) | Pins, the nonce source and the build files, nothing else. |

<p align="center"><img src="../../docs/assets/platform-parts.svg" alt="Your code, the core and the drivers are the same on every board; the build picks the OS port, the stack ports and the board." width="900"></p>

Which ones a fourth board needs depends on what already exists:

| Your board | You write |
| --- | --- |
| Runs an OS port that exists (posix, freertos, zephyr) and a stack port for each transport you want | A board folder only |
| Has a serial HAL, a Bluetooth stack or a sockets library that no port covers | A stack port, and a board folder |
| Runs an OS that has no port | An OS port, and the rest as above |

The boards that exist, and the ports each one uses:

| Board | OS port | Sockets | UART | Bluetooth |
| --- | --- | --- | --- | --- |
| `host` | [`posix`](os/posix) | [`posix.h`](stacks/sockets/posix.h) | [`termios`](stacks/uart/termios) | none: the stub answers `UNSUPPORTED` |
| `esp32s3` | [`freertos`](os/freertos), ESP-IDF flavour | [`lwip.h`](stacks/sockets/lwip.h) | [`esp-idf`](stacks/uart/esp-idf) | [`nimble`](stacks/bluetooth/nimble) |
| `pico2w` | [`freertos`](os/freertos), plain FreeRTOS | [`lwip.h`](stacks/sockets/lwip.h), optional | [`pico`](stacks/uart/pico) | [`btstack`](stacks/bluetooth/btstack), optional |
| `nrf52840dk` | [`zephyr`](os/zephyr) | none: [`udp_stub.c`](boards/nrf52840dk/udp_stub.c) answers `UNSUPPORTED` | [`zephyr`](stacks/uart/zephyr) | [`zephyr`](stacks/bluetooth/zephyr) |

A driver whose stack port a board lacks still builds there: its `Connect` and `Use` return `UNSUPPORTED`.

### A board

The contract is [`board.h`](boards/host/board.h). The drivers find it as `"board.h"` through the include path that your build files set.

```c
#define TPP_BOARD_NONCE tpp_board_nonce
uint32_t tpp_board_nonce(void *user);
extern const tpp_board_uart tpp_board_uarts[];
extern const uint32_t tpp_board_uart_count;
```

From `boards/host/board.h`. You write:

| What | Notes |
| --- | --- |
| `TPP_BOARD_NONCE` and `tpp_board_nonce` | Four fresh bytes from a real source, never 0. Returns 0 for "no value now". Define the macro as `NULL` when the board has no real source. |
| `tpp_board_uarts` and `tpp_board_uart_count` | The UARTs by number, with their pins (-1: not used) and baud rate. The array has one unused entry after the real ones. 0 on `host`. |
| Build files | In the protocol of the board's SDK: see [how an application picks its board](#how-an-application-picks-its-board). |
| `board_config.h` | Optional. `esp32s3` and `pico2w` keep their settings there. |
| An example and a `build.sh` | Every board has an `examples` folder and a script that builds it. |

Copy from: [`esp32s3`](boards/esp32s3) (ESP-IDF), [`pico2w`](boards/pico2w) (Pico SDK) or [`nrf52840dk`](boards/nrf52840dk) (Zephyr), whichever has your SDK. Its
`board.c` and the top of its `board.h` say what the nonce can and cannot know.

The test that must pass is the build script of the board. `host` has unit tests of its nonce, [`board_test.cc`](boards/host/board_test.cc) and
[`board_fail_test.cc`](boards/host/board_fail_test.cc); the other three have none, and their scripts compile and link their examples:

```sh
bazelisk test //link/platforms:board_test //link/platforms:board_fail_test
link/platforms/boards/esp32s3/build.sh ../build-esp32s3
```

Run the second from the root of the repository; the argument is a directory outside it. Each script reads its tools from the environment, finds nothing by itself and
downloads nothing. A missing tool ends it with status 3 and names it. The other statuses are 0 (all built), 1 (a project failed: the table it ends with says which) and 2 (bad arguments).

| Script | Must be set | Optional, or found on `PATH` when unset |
| --- | --- | --- |
| [`boards/esp32s3/build.sh`](boards/esp32s3/build.sh) | `TPP_IDF_PATH`, `TPP_XTENSA_BIN` | `TPP_IDF_PYTHON` (the Python of ESP-IDF's environment), `TPP_CMAKE`, `TPP_NINJA`, `TPP_ESPTOOL_DIR`, `TPP_ESP_ROM_ELFS` |
| [`boards/pico2w/build.sh`](boards/pico2w/build.sh) | `TPP_PICO_SDK`, `TPP_FREERTOS_KERNEL`, `TPP_ARM_GCC_BIN` | `TPP_CMAKE`, `TPP_NINJA`, `TPP_PYTHON` |
| [`boards/nrf52840dk/build.sh`](boards/nrf52840dk/build.sh) | `TPP_ZEPHYR_BASE`, `TPP_ZEPHYR_SDK`, `TPP_ZEPHYR_MODULES` | `TPP_PYTHON`, `TPP_CMAKE`, `TPP_NINJA`, `TPP_DTC` |

`TPP_IDF_PATH` is the ESP-IDF directory (it holds `tools/cmake/project.cmake`), `TPP_XTENSA_BIN` the directory of `xtensa-esp32s3-elf-gcc`, `TPP_PICO_SDK` the Pico SDK, `TPP_FREERTOS_KERNEL` the
FreeRTOS-Kernel, `TPP_ARM_GCC_BIN` the directory of an Arm GNU compiler, `TPP_ZEPHYR_BASE` Zephyr, `TPP_ZEPHYR_SDK` its SDK and `TPP_ZEPHYR_MODULES` a
`;`-separated list of module directories. The top of each script has the exact requirements. Each script ends with a table of what every image holds.

The stack ports, the OS ports, the CAN ports and the MQTT ports have a page of their own: [The ports of a board](ports.md).

## The rules a port keeps

| Rule | What it means |
| --- | --- |
| No Link call from a stack's callback | A callback runs on the stack's own task, thread or interrupt. It calls `tpp_bt_post`, which puts a record in the hand-over queue and wakes the application's task. For a queue of your own, put, then `tpp_os_signal_wake` (`tpp_os_signal_wake_from_isr` in an interrupt). A port whose callbacks run in an interrupt defines `TPP_BT_PORT_IN_ISR`. |
| No heap | A port allocates nothing and keeps no global: its state is the caller's storage (`tpp_os_signal`, `tpp_uart`, `tpp_bt_port`). The libraries underneath may allocate their own memory. `link/bazel/checks/check_no_alloc.sh` checks the core archives, not the platform layer, so this is held by review. |
| Entropy from a real source, else refuse | `tpp_board_nonce` reads the hardware generator or the operating system's, never returns 0 as a value, and returns 0 ("no value now") when it has none; the first step of a conn then answers `IO` and asks again. A board with no source defines `TPP_BOARD_NONCE` as `NULL`, and the step answers `INVALID_ARGUMENT`. No board makes a value up: a program with no source gives `config.nonce` a counter that survives a restart. |
| One notification open at a time | `tpp_bt_port_notify` starts one notification and the binding offers the next only after the `TPP_BT_NOTIFIED` record of the first. Each notify that answers `OK` is followed by exactly one `TPP_BT_NOTIFIED`, unless the connection ends first. A buffer that the port cannot get is `NOTIFIED(WOULD_BLOCK)`, not a wait. |
| `Use` never stops what the application started | `Use` borrows. It never stops the stack, its advertising or its connection, never closes the descriptor or the UART it was given (`tpp_uart_adopt`), and closing only unbinds. `Connect` owns what it opened. |

Two more that the code relies on: a port's calls never block (a wait aside), and a link belongs to the task that made its signal, so make the link and run its loop in one task.

## What was verified

`host` was run on macOS only; Linux was not run. Four words are used, and they mean this:

- **tests ran**: a test of the repository ran and passed.
- **ran on a board**: the thermometer of `examples/esp32s3` ran on an ESP32-S3 with that transport (`examples/esp32s3/README.md` holds the record).
- **compiles only**: compiled and linked; nothing has run on hardware.
- **not built**.
- **not supported**: the code answers `UNSUPPORTED`.

On hardware, Bluetooth (with a Pixel 9 Pro on Android 17), serial over the chip's USB socket and UDP over Wi-Fi have run on an ESP32-S3; for UDP the log of the board says "201 calls taken at 250 ms, one at 1000 ms, no reset" (rev v0.2, 2026-12-28, the board's own network; the output of the app was not kept). The MQTT variant has started its connections on the board, but no call over it is recorded. Nothing has run on a Pico 2 W or an nRF52840 DK.

| Board | UDP | Serial | Bluetooth |
| --- | --- | --- | --- |
| `host` (macOS) | tests ran | tests ran (a pty) | not supported (the binding is tested with a fake stack) |
| `esp32s3` (ESP-IDF 6.1.0) | ran on a board (the board's own network) | USB socket: ran on a board; UART pins: compiles only | ran on a board (Pixel 9 Pro, Android 17) |
| `pico2w` (Pico SDK 2.3.1, FreeRTOS-Kernel V11.3.3) | compiles only (optional target) | compiles only | compiles only (optional target) |
| `nrf52840dk` (Zephyr 4.5.1) | not supported | compiles only | compiles only, without pairing |

On `nrf52840dk` the build has no SMP, so the option `encrypted` answers `UNSUPPORTED`.

| OS port | State |
| --- | --- |
| `posix` | tests ran |
| `freertos` | tests ran, in QEMU (`mps2-an385`), with the tick on; the widening of the tick count: tests ran on a computer |
| `freertos`, tickless idle | written, not run (QEMU, second configuration) |
| `freertos`, ESP-IDF flavour | compiles only |
| `freertos`, Pico flavour (`time_us_64`) | compiles only (checked as a syntax check with a stub of the SDK's timer header; the board build is not run here) |
| `zephyr` | tests ran, in QEMU (`qemu_cortex_m3`) |

| Build system | State |
| --- | --- |
| Arduino on ESP32 | not built |
| PlatformIO | not built |

## Licences

Two parts of the Pico 2 W board are not part of this repository and are never copied into it: BTstack, and the radio driver that the Pico SDK ships. Their targets
(`tpp_link_btstack` for Bluetooth, `tpp_link_udp` for UDP) are optional, and nothing else depends on them. What the licence files say, read on 2026-12-27 in Pico SDK 2.3.1 (the copy the Pico build tests use). The files are quoted by name and put in other words; nothing here
is a legal reading of how they combine.

| File (in the Pico SDK) | What it says |
| --- | --- |
| `lib/btstack/LICENSE` | BlueKitchen's licence, a three-clause BSD text with a fourth clause: any redistribution, use or modification is for personal benefit and not for a commercial purpose or monetary gain. It ends by asking whoever wants commercial licensing options to contact BlueKitchen at the address in the file. |
| `src/rp2_common/pico_btstack/LICENSE.RP` | A licence from Raspberry Pi Ltd to a "Customer", any purchaser of a "Product" (Pico W, Pico WH, Pico 2 W, Pico 2 WH and RM2). It grants the right to use, copy, store, develop, modify and transmit BTstack to use it with or build it into Products or Customer Products, and to distribute it as part of them. All use by the Customer is limited to Products or Customer Products. BlueKitchen keeps its rights; no licence is implied. |
| `lib/cyw43-driver/LICENSE.RP` | A licence from Raspberry Pi Ltd to use the software only with its RP2040 or another semiconductor device that it makes; redistribution and use are tied to such a device. It adds that the software is also available from its copyright owner under other terms (`lib/cyw43-driver/LICENSE`, whose clause 3 is the same personal-benefit clause as BTstack's). |

The files do not say which of the two BTstack licences governs a given product. Whoever ships a product reads them.

## How an application picks its board

The application source is the same on every board; the build chooses. These are the lines of the examples in this repository.

**ESP-IDF**, a component added before `project()`, from [`boards/esp32s3/examples/cpp/CMakeLists.txt`](boards/esp32s3/examples/cpp/CMakeLists.txt):

```cmake
list(APPEND EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/../../tpp_link")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
```

and the component that calls the factories asks for it, from [`boards/esp32s3/examples/cpp/main/CMakeLists.txt`](boards/esp32s3/examples/cpp/main/CMakeLists.txt):

```cmake
idf_component_register(SRCS "main.cpp" REQUIRES tpp_link freertos)
```

**Pico SDK**, after `pico_sdk_init()`, from [`boards/pico2w/examples/serial/CMakeLists.txt`](boards/pico2w/examples/serial/CMakeLists.txt):

```cmake
include("${CMAKE_CURRENT_LIST_DIR}/../../tpp_link.cmake")
add_executable(link_pico2w_serial main.c)
target_link_libraries(link_pico2w_serial tpp_link FreeRTOS-Kernel-Heap4 pico_stdlib)
```

**Zephyr**, a module and a configuration file, from [`boards/nrf52840dk/examples/serial/CMakeLists.txt`](boards/nrf52840dk/examples/serial/CMakeLists.txt):

```cmake
set(EXTRA_CONF_FILE "${CMAKE_CURRENT_LIST_DIR}/../../serial.conf") # the Link options of the board
list(APPEND ZEPHYR_EXTRA_MODULES "${CMAKE_CURRENT_LIST_DIR}/../../../../zephyr") # the Zephyr module of Link: link/platforms/zephyr
```

`serial.conf` ([`boards/nrf52840dk/serial.conf`](boards/nrf52840dk/serial.conf)) switches Link on with `CONFIG_TPP_LINK=y`. The Zephyr board picks the Link board: `CONFIG_TPP_LINK_BOARD_NRF52840DK` is on when the Zephyr board is `nrf52840dk`, in
[`zephyr/Kconfig`](zephyr/Kconfig). Any other Zephyr board builds the core, the conn layer, the hand-over queue and the OS port.

**Bazel**, a flag; the default is `host`. [`BUILD.bazel`](BUILD.bazel) documents it, and this is the command that builds the thermometer for it:

```sh
bazelisk build --//link/platforms:board=host //link/examples:thermometer
```

**CMake**, an option; the default is `host`, which includes [`boards/host/board.cmake`](boards/host/board.cmake). From [`../CMakeLists.txt`](../CMakeLists.txt):

```cmake
set(TPP_LINK_BOARD "host" CACHE STRING "The board: host (a computer), or another folder of link/platforms/boards")
```

With a value that has no `board.cmake`, or a Bazel value other than `host`, only what needs no OS is built: the core, the conn layer and the hand-over queue. A new board
is a new value of the Bazel flag, with a `config_setting` and a branch in the `select`s of `BUILD.bazel`, or a `board.cmake` in its folder. The other boards
use the protocol of their SDK instead, because a file of Link's own cannot drive those builds.
