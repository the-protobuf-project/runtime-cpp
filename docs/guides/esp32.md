<!-- SPDX-FileCopyrightText: 2026 The Protobuf Project authors -->
<!-- SPDX-License-Identifier: Apache-2.0 -->
# ESP32-S3

The device of this runtime on an ESP32-S3: the thermometer of [`examples/esp32s3`](../../link/examples/esp32s3). The application knows no wire, no operating system and no board. The build chooses the board. The general guide is [link's ESP32-S3](https://github.com/the-protobuf-project/link/blob/main/docs/guides/esp32.md).

## Build

You need ESP-IDF 6.1.0 and its Xtensa toolchain installed. Nothing here downloads them.

```sh
cd link/examples/esp32s3
idf.py set-target esp32s3 build                                                       # Bluetooth, C++
idf.py -D SDKCONFIG_DEFAULTS="sdkconfig.defaults;sdkconfig.udp" set-target esp32s3 build   # UDP over Wi-Fi (set the SSID in menuconfig)
idf.py -D SDKCONFIG_DEFAULTS="sdkconfig.defaults;sdkconfig.usb" set-target esp32s3 build   # serial over the chip's USB socket
TPP_IDF_PATH=/path/to/esp-idf TPP_XTENSA_BIN=/path/to/xtensa/bin TPP_IDF_PYTHON=/path/to/idf/python \
  bash link/platforms/boards/esp32s3/build.sh OUTPUT_DIRECTORY    # from the root of the repository; needs ninja; ELF files of every project, offline
```

The first of the three also has a C twin (`sdkconfig.c`) and an MQTT variant (`sdkconfig.mqtt`, C++ only). `LINK_EXAMPLE_WIFI_OWN` makes the board's own network in the UDP and MQTT variants. The variants and their settings are in [the example's README](../../link/examples/esp32s3/README.md).

> [!NOTE]
> Not tried: every ESP-IDF command on this page, here. No SDK is installed on this machine.

## In a project of your own

Add the component before `project()`, and ask for it where the factories are called:

```cmake
list(APPEND EXTRA_COMPONENT_DIRS "../runtime-cpp/link/platforms/boards/esp32s3/tpp_link")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
# in main/CMakeLists.txt:
idf_component_register(SRCS "main.cpp" REQUIRES tpp_link freertos)
```

The starter service as firmware, in C and in C++, is in [`examples/starter`](../../link/examples/starter/README.md). It needs nanopb. The program of the computer for the board is `thermometer_app`:

```sh
bazelisk run //link/examples:thermometer_app -- udp DEVICE_ADDRESS:4000
bazelisk run //link/examples:thermometer_app -- serial /dev/cu.usbmodem2101
bazelisk run //link/examples:thermometer_app -- mqtt BROKER_ADDRESS:1883
```

> [!NOTE]
> Not tried: those three commands, here.

> [!TIP]
> A phone keeps its half of a bond. After every flash, remove the board in the phone's Bluetooth settings ("forget"). The bonds of the board live in RAM, and a restart loses them.

> [!TIP]
> If the board sees 2 MB of flash and has 8 MB, the header of the image says 2 MB. `sdkconfig.defaults` sets `CONFIG_ESPTOOLPY_HEADER_FLASHSIZE_UPDATE=y`, so `idf.py flash` asks the chip. A merged image needs `--flash_size 8MB`. The example's README has the details.

## What ran on a board

Only the ESP32-S3 has run anything on a real board. Three variants ran, from the record in [the example's README](../../link/examples/esp32s3/README.md):

- Bluetooth (NimBLE, peripheral), C++: with a Pixel 9 Pro on Android 17. It connected, published readings and answered the interval call.
- Serial over the chip's USB socket, C++, with `thermometer_app` on the computer.
- UDP over Wi-Fi, C++, on the board's own network, with `thermometer_app` on the computer.

MQTT over Wi-Fi, on the network of the board and with a test broker: 3,946 calls on 2026-12-28, none answered wrong.

Not run: UDP and MQTT through a router, the C twin, a run of minutes, a restart with a bond, and anything on iOS.

## What each board has done

Four words are used. **Tests ran**: a test of the repository ran and passed. **Ran on a board**: the thermometer ran on that board with that wire. **Compiles only**: compiled and linked. **Not supported**: the code answers `UNSUPPORTED`.

| Board | UDP | Serial | Bluetooth |
| --- | --- | --- | --- |
| host (macOS only; Linux not run) | tests ran | tests ran (a pty) | not supported (the binding is tested with a fake stack) |
| esp32s3 (ESP-IDF 6.1.0) | ran on a board (the board's own network) | USB socket: ran on a board; UART pins: compiles only | ran on a board (Pixel 9 Pro, Android 17) |
| pico2w (Pico SDK 2.3.1, FreeRTOS-Kernel V11.3.3) | compiles only (optional target) | compiles only | compiles only (optional target) |
| nrf52840dk (Zephyr 4.5.1) | not supported | compiles only | compiles only, without pairing |

The nRF52840 DK build has no SMP, so `encrypted` answers `UNSUPPORTED` there. The operating system ports: posix tests ran. FreeRTOS tests ran in QEMU (`mps2-an385`), and its ESP-IDF flavour compiles only. Zephyr tests ran in QEMU (`qemu_cortex_m3`). Arduino on ESP32 and PlatformIO are not built.

BTstack and the radio driver that the Pico SDK ships are not part of this repository and are never copied into it. Their targets are optional, and nothing else depends on them. BTstack's own licence leaves out commercial purposes. A second file in the Pico SDK grants BTstack to purchasers of the Pico W family boards for their products, and the radio driver's licence ties it to Raspberry Pi chips (read in Pico SDK 2.3.1; [the files and what they say](../../link/platforms/README.md#licences)). Whoever ships a product reads them. This is not legal advice. To port to another board, see [how to add a board](../../link/platforms/README.md).
