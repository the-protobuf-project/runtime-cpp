<!-- SPDX-FileCopyrightText: 2026 The Protobuf Project authors -->
<!-- SPDX-License-Identifier: Apache-2.0 -->
# firmware

**The device side of an application: pins, a life of a few states, a safe value for every output, a crash loop rule, and one task that waits on the link.**

`firmware` is a member of runtime-cpp. It sits on top of [`link`](../link) and is built for devices that run an application that a generator wrote. Link never includes it.
It is **build 1**: what the first application, Blink, needs, with an interface that is meant to stay.

> **Status: draft.** Everything here was compiled and tested **on a computer**, over a simulated chip and Link's memory transport. A part of it
> **ran on one ESP32-S3** with ESP-IDF, on 28 December 2026 (see "What ran on a board"). The times (safe after 5 s, watchdog 8 s, ...) are first values.

## Layers

| Layer | What | Where |
| --- | --- | --- |
| 1 | A hw implementation for one chip or framework | `hw/sim` (computer); `hw/esp-idf` (ESP32-S3: a part ran on a board) |
| 2 | `tpp/hw.h`: C, 10 functions, returns 0 or a Link code | `include/tpp/hw.h` |
| 3 | Parts: `Led`, `Button`. They call hw and know no runner and no Link | `include/tpp/firmware/parts/parts.hpp` |
| 4 | The library `tpp::fw`: runner, life, alarms, crash loop, application base | `include/tpp/firmware/`, `src/` |
| 5 | The application (generated base, owner's class) | not here; `tests/lamp_app.hpp` shows the shape |

<p align="center">
  <img src="../docs/assets/firmware-layers.svg" alt="The layers of the firmware library: the application calls tpp::fw, which uses parts and Link; parts call tpp/hw.h, which hw/sim or hw/esp-idf implements." width="900">
</p>

Each layer calls only the one below it; Link stands beside the library.

Link stands beside: the runner owns a `tpp::link::Connection`, pumps it and waits on it. Time and the wait are Link's os layer and are used unchanged.

## Layout

```text
include/tpp/hw.h               layer 2 (C11)
include/tpp/firmware/app/api.h     #define TPP_FW_API 1: the number of the interface
include/tpp/firmware.hpp       the one header an application includes
include/tpp/firmware/*.hpp     runner, app, parts, life, alarms, holds, wiring, retained, hook
src/                           the non-template code
device/                        the standard device service, compiled in a project (it needs the generated messages)
hw/sim/                        the simulated chip: pins, reset reason, retained block, watchdog, restart
hw/esp-idf/                    the implementation for the ESP32-S3 with ESP-IDF (a part ran on a board, see below)
ctl/                           the command-line client of a service, for a computer
gateway/link-host/             the Rust library under the gateway of a project: Link's C core on a serial line, for a computer
crypto/                        the cryptography of an encrypted link, and what turns it on in a build (see "Encryption" in device-service.md)
hw/arduino/                    pins, watch, ADC and PWM over the Arduino API of the ESP32-S3 (compiled and linked, never run)
boards/esp32s3/                the board: its pin table and the ESP-IDF component files
tests/                         the test programs, the rig, and tests/fixture (Link code of a small service)
checks.conf                    what tools/check_headers.sh and check_no_alloc.sh read
```

## Build and test

You need CMake 3.20 or newer, a C11 and a C++20 compiler. From the root of the repository:

```sh
cmake -S . -B build -DTPP_BUILD_TESTS=ON -DTPP_LINK_VECTORS_DIR=/path/to/link/vectors
cmake --build build -j8
ctest --test-dir build -R 'firmware|line_limit|doc_comments|members'
```

`TPP_LINK_VECTORS_DIR` is Link's own test vectors; without it Link prints a warning and skips those tests. The tests use googletest when it is installed, and else
Link's small stand-in (`link/tests/minigtest`). The firmware tests need Link's host board (the posix os layer and the memory transport).

With the sanitizers (the CMake build has no switch for them; `-fsanitize` goes into the flags):

```sh
cmake -S . -B build-san -DCMAKE_BUILD_TYPE=Debug -DCMAKE_C_FLAGS='-fsanitize=address,undefined' -DCMAKE_CXX_FLAGS='-fsanitize=address,undefined'
```

With Bazel, every module is a package (`firmware.bzl`): `//firmware` is the library, `//firmware/hw/sim` the simulated chip, `//firmware/ctl` the client (with nanopb).
`bazel test //firmware/...` runs the same tests as CMake, the header check and the no-heap check included; `--config=asan` adds the sanitizers. crypto/ needs Mbed TLS 4 and is built by CMake only.

Using it from another CMake project: `add_subdirectory(firmware)`, then link `tpp::firmware` and, for a test on a computer, `tpp::firmware_hw_sim`.
A board links its own implementation of `tpp/hw.h` instead of `tpp::firmware_hw_sim`.

What the firmware does for an application, part by part, has a page of its own: [What the firmware does](what-it-does.md).

## What an application base uses

A generated base is "tables and bindings only". The names it uses, all in `tpp::fw` (see `tests/lamp_app.hpp`, written by hand as a generator would):

| Name | Use |
| --- | --- |
| `AppBase<App>` | The base of the base. `bind_runner(conn, runner)` calls the optional `started()`, `link_up()`, `link_lost()` of the owner's class; `answer(reply, rep, call)` answers a method, or `UNIMPLEMENTED` when the device does not serve. |
| `Runner`, `RunnerOptions` | `wire`, `add`, `attach`, `watch`, `boot`, `start`, `once`, `every`, `post`, `run`. |
| `Wire`, `Role`, `Active` | The wiring table; `needs_link` and `safe` have no default, so a generator cannot leave it out. |
| `Led`, `Button`, `Part` | The parts. |
| `Hook<Arg>`, `Record` | A small callable kept in place (no heap), and what a post carries. |
| `Life`, `LifeName` | The states. |

A method the application does not have is simply not bound, so Link answers `UNIMPLEMENTED` itself.

## An application in C

`tpp/firmware/app/app.h` (C11) is a thin C interface over the same library: `tpp_fw_led_*` for both kinds of LED, `tpp_fw_button_*`, `tpp_fw_analog_*`, `tpp_fw_dimmer_*`, and
`tpp_fw_runner_*` for alarms, posted records, the life and a restart. The C side has handles, never storage. A generated App in C++ passes the calls on, with
`tpp/firmware/app/app_c.hpp`: a new part adds a `CHandle` there and its functions in `app.h`. The generated App calls the owner's `NAME_pressed` and `NAME_released` for each button NAME.
Settings are read by name with `tpp_fw_number_setting_get`, `tpp_fw_flag_setting_get` and `tpp_fw_bytes_setting_get`, and the App calls the owner's `settings_changed`.
Remembered values have typed functions in the generated `NAME.app.h`, `NAME_remembered_FIELD_get`, `_keep` and `_forget`, over `tpp/firmware/settings/remembered.h`. A C application
cannot refuse a setting (`settings_allowed`): that is for C++ only.

## The command-line client

`ctl/` (`tpp::ctl`, target `tpp::firmware_ctl`) is the library behind the program `NAME_ctl` of a project: `NAME_ctl PORT COMMAND --field value`. The generator writes only a table of the methods, the
fields and the enum values (`gen/host/NAME.ctl.cpp`); nanopb's descriptors say where each field is in memory. **It is for a computer and not for a device**: it uses the heap. A build has the target
when it has nanopb and Link's serial driver.

- **Fields:** `--on`, `--phase PASSED`, `--color.hue_degrees 200`; a list grows with each `--numbers 4`; a message in a list has its place, `--points.0.x 1`; bytes are hex digits; `{}` is a message
  that is there and empty. `-` and `_` in a name are the same. A text or a number that does not fit is refused before the port is opened. The rules of the proto (`gte`, `lte`) are the device's to check.
- **The answer** is one line of JSON for each reply, with the names of the proto. 64-bit numbers are in quotes, bytes are hex digits: that differs from proto3's JSON, which has base64.
- **Streams:** answers are printed as they come. Requests come from the command line (one item) or from standard input, one line of `--field value` for each item.
- **Options** stand before PORT: `--timeout SECONDS` for the call, `--stay SECONDS` to stay connected after the answer, or to end a stream of answers. Without these two a call has the time of Link's
  rules, and a stream up to 34 minutes.
- **Exit code:** 0; 1 with one sentence when the port, the device or the call failed; 2 for a wrong command line.
- **Encryption:** `--key-file PATH` and `--key-id N` (1 when not given), before PORT, for a device with a key. PATH is the file that `fw key new` wrote. The key is never on the command line and never
  printed; with a key the program never opens a plain link. Only a build with encryption has this (`enabled = yes` in `config/encryption.ini`, or `TPP_LINK_SECURITY=ON`); another one says so.

Its test is `examples/kinds` of the firmware repository, over a pseudo-terminal. No board has met it.

## hw.h

| Function | What it does |
| --- | --- |
| `tpp_hw_pin_setup(pin, mode, start_level)` | Makes a pin an input (with or without a pull) or an output at `start_level`, in one action. |
| `tpp_hw_pin_write(pin, level)` | Drives an output; safe from an interrupt. |
| `tpp_hw_pin_read(pin, &level)` | Reads a pin; safe from an interrupt. |
| `tpp_hw_pin_watch(pin, edge, what, post, ctx)` | An interrupt calls `post(ctx, what, level)` on the edge; `EDGE_NONE` stops it. |
| `tpp_hw_restart()` | Restarts the chip; only the simulator returns. |
| `tpp_hw_reset_reason(&reason)` | Why the chip started: power-on, pin, software, watchdog, brownout, wake, crash. |
| `tpp_hw_watchdog_start(ms)` | Arms or re-arms the watchdog; 0 stops it (`UNSUPPORTED` when it cannot be stopped). |
| `tpp_hw_watchdog_feed()` | Feeds it. |
| `tpp_hw_rgb_write(pin, r, g, b)` | Shows a colour on an addressable LED (WS2812); on the ESP32-S3 it keeps the task about 0.33 ms (calculated, not measured). |
| `tpp_hw_retained(&block, &size)` | A block of 64 to 512 bytes, 8-aligned, that survives a restart. |

`tpp/hw_analog.h` has the analog functions: `tpp_hw_adc_read_mv`, `tpp_hw_pwm_setup`, `tpp_hw_pwm_write`, and `tpp_hw_pwm_stop`, which gives a channel back.
`tpp/hw_store.h` has the store: `tpp_hw_store_get`, `tpp_hw_store_put`, `tpp_hw_store_erase`, and `tpp_hw_store_next`, which finds the keys that have a value. A chip that has no store can leave it out: a program that uses no `Store` never calls it.

Later groups, **named and not built**: buses (I2C, SPI), sleep, random bytes, identity, update.

## Smooth colours

`RgbLed::show(Colour)` shows a colour. `FromHsv(hue, saturation, brightness, full)` makes one from the numbers of a colour wheel. `Glow` (`tpp/firmware/effects/fade.hpp`) makes it change smoothly: `glow.to(runner, colour, ms)` and `glow.breathe(runner, low, high, period, ms)`.
It sends 40 frames a second while the colour changes and none when it stands still. After the library made the LED safe (the hold time, a lost link with `needs_link`) it sends none until the next call. A program that shows what a peer told it calls `runner().check_peer(true)` in `started()`: then
`link_lost()` also comes when the peer is gone without a word.

## Adding a part

A part is one class on top of `tpp/hw.h`; it knows no runner and no Link. The parts so far: `Led`, `RgbLed`, `Button`, `AnalogSensor`, `Dimmer`.
1. **hw first.** If the part needs a chip function that does not exist, add it to a header of `include/tpp/` (`hw_analog.h` is the example), with a doc comment that says
   every refusal. Write it in `hw/sim/` (a state a test can set, and a line in the action log) and in `hw/esp-idf/`; add the framework component to `REQUIRES` in
   `boards/esp32s3/tpp_firmware/CMakeLists.txt`.
2. **The part.** `include/tpp/firmware/NAME.hpp` and `src/NAME.cpp`, class `final : public Part`, built from a `Wire` (`constexpr explicit NAME(const Wire&)`). Give it
   `start()`. If its safe state is more than a pin level, give it `make_safe()`, `away_from_safe()` and `needs_link()` as `Dimmer` does.
   Every output gives `max_hold_ms()`, `writes()` (only the application's writes that worked) and `at_safe()`: the runner enforces the hold time with them. A sensor has no safe state: say
   what it shows when it cannot read. Add it to `firmware.hpp` and the `.cpp` to `add_library(tpp_firmware ...)`.
3. **The wiring.** If it needs a new `Role`, add it to `wiring.hpp`. The generator (`protoc-gen-firmware`) maps the `part:` word of firmware.yaml to the class: that is
   all an owner writes. Boards without the hw function answer `UNSUPPORTED` and the part is faulty, the device goes on.
4. **Tests** in `tests/NAME_test.cpp` over the simulated chip: boot, the safe value, a refusal, and (with `tests/more_app.hpp`) a lost link. Add the name to the list in
   `tests/CMakeLists.txt`. Files stay under 200 lines and every public name has a doc comment.
5. **ESP-IDF**: compile it (`examples/blink/esp-idf`). Compiled is not tested, and tested on a computer is not run on a board.

The standard device service, encryption and the Arduino build have a page of their own: [The device service, encryption and Arduino](device-service.md).

## Not in build 1

- `kept` (values that survive a restart), the restore after deep sleep, and `want_link()` (a link only on demand): these are the **battery build's**.
- A hold time for each write (`hold_ms` in a command); the state Updating.

## What ran on a board

One ESP32-S3 with ESP-IDF, over its USB socket, on 28 December 2026, with the examples of the firmware repository:

- **A button, an analog sensor and a dimmer** (`parts` in C++, `parts-c` in C): 17 of 17 checks each.
- **An RGB LED** (copies of `blink` and `blink-c`, with Link on USB): `blink` switched it, `blink-c` answered get, on and off.
- **The hold time:** `max_hold_ms` 5000 switched the dimmer off after 5003 and 5005 ms. Writes every 2 s kept it on for 9 s.
- **Encryption over USB** (`build-light`): the right key opens a session, and a colour was set and read back; 20 sessions in a row. A wrong key, a wrong number and no key get no session.
- **The store:** a colour that the application kept by hand came back after a restart by reset.

**Not run on a board:** a power cut, encryption over Bluetooth, the generated `Remembered`, the switch between USB and Bluetooth, and a project from `fw new`.
No run is recorded for the claim and its factory reset, for `tpp_hw_store_next` and for Arduino.

## What the tests are, and are not

The programs run **on a computer**: the store with a power loss at each flash step, the claim, alarms, post from another thread, every life move, safe values (Boot, Safe, `safe_after`), a restart in each state, the crash loop,
a damaged block, the watchdog, the parts, and one end-to-end test over Link's memory transport with a small service (`tests/fixture`, made once by `protoc-gen-link` with
`gen.sh`; refused: an unknown id, a payload too long, bad bytes, and a method the application lacks). They show the logic. They do not show timing on a chip, an interrupt
on real silicon, or a real watchdog.
