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
crypto/                        the cryptography of an encrypted link, and what turns it on in a build (see "Encryption")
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

Using it from another CMake project: `add_subdirectory(firmware)`, then link `tpp::firmware` and, for a test on a computer, `tpp::firmware_hw_sim`.
A board links its own implementation of `tpp/hw.h` instead of `tpp::firmware_hw_sim`.

## What it does

**The runner** (`tpp::fw::Runner`) is one task. A round takes the posted records, runs the due alarms, pumps the Connection and then waits **once**, on the Link
connection if its transport has a wait, else on one os signal. `post()` (from a task) and `post_from_isr()` (from an interrupt) hand a record over and wake it;
a full queue drops the record and counts it (`dropped_posts()`); each watched button and pin is then read again, so the last event tells the true state. `once()` and `every()` set alarms. No heap, no recursion, no global constructor with an effect.

**The life** is one state machine: `Boot` (0), `Check` (1), `Unclaimed` (2, only with the claim), `LinkWait` (3), `Running` (4), `LinkLost` (5), `Safe` (7). The numbers are the health byte of the design
and do not change; 6 (Updating) is for a later build. Boot goes to Check or Safe, Check to LinkWait or Safe, LinkWait to Running, Running to
LinkLost, LinkLost to Running, and every state to Boot by a restart. Safe leaves only by a restart.

<p align="center">
  <img src="../docs/assets/firmware-life.svg" alt="The life states: Boot goes to Check, Check to LinkWait, LinkWait to Running; Running and LinkLost swap with the link; Boot or Check can end in Safe, which only a restart leaves." width="900">
</p>

The life without the claim: six states; Safe is left only by a restart. With the claim, Unclaimed stands between Check and LinkWait.

**Safe values.** `Runner::boot()` is the first act of a device: every output of the wiring table is set up **at its safe level, in one action**, before a part or the
application runs, and one that the chip refuses does not stop the others. Safe does the same and keeps it. After the link has been lost for `safe_after` (5 s), the outputs that **need the link** go to their safe level and stay
there until the application sets them again; one that it switches on while there is no link goes back after the same time.
**The hold time** (`max_hold_ms` in the wiring, `holds.hpp`): an output that is away from its safe level goes there when the application has not written it for that long. The link does not matter, nor the
life state, nor a full alarm table. A repeated write of the same value starts the time again; a refused write does not. When the chip refuses the safe level, the runner tries again every second. For an
`RgbLed` that a `Glow` moves, the write is the call of `to()` or `breathe()`; the frames are none, so a breath that nobody asks for again ends. The end can come late by the longest handler, and early
by the handler that wrote. A handler that never returns is ended by the watchdog (8 s), and `boot()` then makes the outputs safe. So a hold time under 1 s is no safety bound. A link that the program closes itself is a lost link too: LinkLost, `safe_after`, `link_lost()`, counted once.

**Commanded pins after a crash.** A panic can restart the processor and leave the pads as they are, so a pin that a command had driven would stay on. The commanded outputs and
their safe levels are therefore noted in the retained block (bytes 44 to 63, with a check value), and `boot()` puts them safe before anything else. A damaged note means no pin.
This was tried on the simulated chip (`sim::pads_survive`); it is **not confirmed on a board**, neither that the pads stay driven nor that the note survives. Until `boot()` runs, only a pull resistor helps.

**The crash loop rule.** The reset reason and a 16-byte block with a check value live in the retained memory. A watchdog, brownout or crash restart adds one;
a power-on or reset-pin start clears the count; a damaged block is a clean start. Three crashes with no 10 minutes of healthy running in between end in **Safe**: the
parts and the application do not start, every output is safe, and the link still opens and **answers** (every method of the application gets `UNIMPLEMENTED`). After one hour in Safe, or
on `restart()`, the device restarts once with one try left.

**The store** (`tpp::fw::Store` over `tpp/hw_store.h`): small values (at most 234 bytes, by a number) that survive a restart. No heap. After a power loss a value is the old
one or the new one. Each has a version and a check value: `load` says `Value`, `Nothing`, `Damaged`, `Newer` or `Failed`, the caller keeps its default for all but the first, and
`failures()` counts what went wrong. A full or damaged store never stops the board. Keys 1 to 63 are the library's, 64 and up the application's; of these, 1000 to 1999 are for the generated remembered values.
**The store keeps room for the owner record, the settings, the hold time, and USB or Bluetooth.** A key of an application is refused (`WouldBlock`) before that room is used; a value that is there may still be changed when it
does not grow. A device whose store an older firmware filled starts as before; its claim is "not kept" until its application erases a value. On NVS the rule is 24 free entries for each page
(`hw/esp-idf/store_room.h`). That makes the room **likely and not guaranteed**: Wi-Fi, Bluetooth and code that calls NVS itself share the partition and are not asked. Only a partition of its own would
guarantee it. The numbers come from reading the source of NVS and a test on a computer, not from a board. The simulated store can lose
its power at every flash step. On the ESP32-S3 it is NVS; the library never erases the partition, which Wi-Fi and Bluetooth use too.

**Remembered values** (`Remembered<T>`, `remembered.hpp`): one value that an application keeps over a power cut. The generator makes one for each field of the message `Remembered` in the
project's proto and loads it before `started()`. `get(value)` is false when there is none, `keep(value)` holds from now on, `forget()` erases. It is a `Kept<T>`, so the flash is written once the
value stood still for 2 s and at most once in 10 s: **a power cut in the first seconds after `keep()` can lose the change.** In front of the value stands a number for the shape of its type. A stored value of
another shape or size, or a damaged one, is ignored: `get()` is false. At most 230 bytes, no heap. The value is stored as it lies in memory, so it belongs to one chip and one compiler, as every
value in that flash does. The rules of a field (`buf.validate`) are not checked by `keep()`. **With the claim they belong to the owner:** a factory reset
and a new claim erase them (below). Without the claim nothing erases them but `forget()`.

**The claim** (`Claim`, `ServeClaim`; off unless the program calls `Runner::claim_by`). A device that nobody has claimed waits in `Unclaimed` with its outputs safe and serves only the
command `claim`; every other method gets `FAILED_PRECONDITION`. In Safe it is the same: with no owner only the claim is answered, it is taken, and the device stays in Safe. A claim over any transport stores the owner flag and the device goes on to LinkWait; a second claim is
answered with ALREADY_EXISTS. Holding the button (5 s, `set_hold_ms`, kept in the store) is a **factory reset**: it erases the settings with their secrets, then every remembered value, then the hold time, then the flag, and restarts.
So a power loss leaves an owned device with default settings, and never a device with no owner and the secrets of the last one. "Every remembered value" is every key from 1000 to 1999 that the store
has, so those of fields that this firmware does not know any more go too. A value that waited for its write is dropped and `get()` is false. If the settings cannot be erased, nothing changes and the device keeps its owner.
**A claim always starts clean**, because an owner can get lost in other ways too (a damaged flag). The claim first reads the flag again: a device whose store failed only at the start keeps its owner and
answers ALREADY_EXISTS. When it cannot be read then either, nothing is erased and the claim is "not kept". Otherwise it erases the settings, the hold time and the remembered values, and then it writes the flag. When some of them are there and cannot be erased, the claim is refused with INTERNAL, "old settings not
erased". Until the flag is in the store, every setting has its default, for the application too, and a write or a reset answers FAILED_PRECONDITION, "the claim is not kept". A remembered value holds in memory only until then,
and a claim that is kept starts with none. While Unclaimed the
application does not run: no `started()`, alarm, posted record, button or `settings_changed()`. No
limit of writes applies. The other keys of an application (from `kFirstAppKey` on, without 1000 to 1999) are not erased: they are its own to clear. "Erased" is what the store does: NVS marks a value as gone, and someone
who reads the flash chip may still find the old bytes. For the hold: when the runner was busy for more than a second, the hold starts again. If the flag cannot be stored, the claim holds until the
next restart, the device runs with the defaults, and the reply says so; another `claim` tries again. **The claim is a flag and no protection: it has no secret.** Whoever reaches the link first can claim the device, and a claim does not say who
calls later. Protection needs a secret and an encrypted link: see "Encryption". It is off unless a project turns it on.

**When the owner is not known.** A flag that could not be read at the start says nothing about an owner. The device waits in Unclaimed, outputs safe, and reads the flag again by itself: after 5 s, then after
10, 20, 40 s and so on, at most every 10 minutes, for as long as it runs. The looks are not counted as failures and not logged. When there is an owner, it goes on as the owner's device with its settings. Until
then the button does nothing, because nobody can say what a hold would give away; a button that is still down when the owner is found must be pressed again. A **damaged** flag is no owner, as said above.

**An owner record of a newer firmware** is an owner. An older firmware refuses the claim with FAILED_PRECONDITION, "owner of newer firmware", erases nothing, and says so in the log once. The device stays in
Unclaimed: outputs safe, no application, the settings give their defaults. With the standard service it also answers `describe` (the life is `UNCLAIMED`), `supported`, `health` and `log_read`, as any owned device does;
every other command gets FAILED_PRECONDITION. Install the newer firmware again, or hold the button: that is the factory reset. In Safe the button does nothing, as on every device.

**Parts.** `AnalogSensor` (one ADC pin, millivolts), `Dimmer` (one PWM pin, 0 to 1000 per mille, 10 Hz to 40 kHz; also a motor driver's enable pin), `Led` (a GPIO, safe level and active level from the wiring: `Led{wire}`) and `Button` (an input with a pull, debounced with an alarm: `Runner::watch`).
**Wiring** is a table of `tpp::fw::Wire{part, pin, role, active, safe, needs_link, max_hold_ms}` (`active` defaults to High, `max_hold_ms` to 0, no limit; `Button{wire, pull, debounce_ms}`).

**The order of an entry.** `app.wire(runner)` (wiring and parts, no link), `runner.boot(now)` (every output at its safe level), then the link is opened, `app.bind(conn, runner)`, `runner.start(now)`, `runner.run()`. `start()` boots by itself if `boot()` was not called, and never boots twice. If the link cannot be opened, the outputs stay safe. **If `wire()` fails, call `runner.boot(now)` anyway and stop there**: it puts every output of the table at its safe level.

**Random numbers (ESP32-S3).** Link refuses a nonce unless a radio or an entropy source is on. The first `tpp_hw_reset_reason` call, which `boot()` makes, starts the ADC source (`tpp_board_entropy_enable`; Kconfig `TPP_FW_ENTROPY_ADC`, default on). An entry needs nothing for it, and the library's own readings of an analog pin pause the source. A program that starts Wi-Fi or Bluetooth calls `tpp_hw_radio_starts()` (`tpp/hw_radio.h`) after `boot()` and just before: the radio feeds the numbers from then on. The generated entry for `transports: [bluetooth]` does it. A program that uses the ADC or I2S by itself calls `tpp_board_entropy_disable()` first.

**USB or Bluetooth in one firmware** (`TransportChoice`, `tpp/firmware/transport/transport.hpp`). Both are in the program and a number in the store says which one the next start opens; the program's
first choice holds until somebody chooses. `use_bluetooth(bool)` of the application base (C: `tpp_fw_use_bluetooth`) writes it, and a restart makes it count. Exactly one is open at a time.
When the chosen one cannot start the other is opened, and in the crash loop the wire comes first. A radio that failed gives the random numbers back to the ADC with
`tpp_hw_radio_failed()`. Tested over the simulated chip with two wires in memory; the drivers of a board are only compiled.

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

## The standard device service

`device/` answers `tpp.firmware.v1.Device` (the protos are in the firmware repository): one call, `ExecuteCommand`, and one topic, `PublishEvent`. A project gets it with
`device_service: true` in `firmware.yaml`. Its sources are compiled **in the project** (CMake: `tpp::firmware_device`), because they need the project's nanopb messages and Link table;
the parts with no message in them (pin rules, commanded pins, log ring, fault counters) are in the library and tested here. The whole is tested in `examples/bench` of the firmware repository.

- **Answered:** `describe`, `supported`, `health`, `log_read`, `log_level`, `restart`, `pin_setup`, `pin_write`, `pin_read`, `pin_watch`, `analog_read`, `pwm_write`, `batch`,
  and `setting_list`, `setting_read`, `setting_write`, `settings_reset` when the program has settings. A command that this device cannot do (no settings, a board with no ADC or PWM) answers
  "not supported here" in its own reply, and `supported` says so. A command that the firmware has never heard of gets the reply `unknown`. To add a command: one row in `device/src/device_rules.hpp` and one line in `device_steps.hpp`.
- **Published:** `started` once for each start, `pin_changed` for a watched pin, `fault` for a part whose last hardware call failed and for dropped posts. The topic is best effort: an event that finds no room waits, and only the newest level of a pin is kept.
- **Pins:** a pin the chip does not have, one the board needs (`boards/NAME/pins.yaml`), one that a part uses, and every pin without `pins: open` is refused, on the device, for each command.
  A commanded output goes back to its safe level when its hold ends, when the link has been lost for `safe_after`, and before a restart by command.
- **Analog and PWM:** `pin_setup` first, under the same pin rules, and only on a pin that the board's table gives an ADC or a PWM. `pwm_hz` is 10 to 40000, and 0 means 1000. A PWM output starts
  at its safe level and goes back to it exactly when a digital output does; a crash is covered by the same note (`pin_memory.hpp`). The four PWM channels are shared with the dimmers: with none
  free, `pin_setup` answers RESOURCE_EXHAUSTED and the pin stays as it was. A pin that is set up for something else gives its channel back.
- **Settings** (`settings.hpp`): a table of rows, one for each field of the product's message `Settings`, over `Store`. OK means that the value is in the flash. An unknown number is NOT_FOUND, a
  wrong type INVALID_ARGUMENT, a value outside its range OUT_OF_RANGE, a full store RESOURCE_EXHAUSTED, a store that fails INTERNAL. After an error of the chip the store is read again: a value that is there after all is a normal change with OK. With "the
  store failed" the old value holds. With "maybe done: store failed" the store could not be read either: the program goes on with the old value, and the flash has the old one or the new one. The next
  read or write that reaches the store finds out, and a new value is then told as a change. In every other case the old value holds. A record of a newer firmware is kept: reads
  give the defaults with FAILED_PRECONDITION, "kept by newer firmware", writes are refused with the same words, and only a reset replaces it. A damaged record answers DATA_LOSS with
  the default, until the next write or reset repairs it. A secret row can be written and is never told: no reply, no event, no log line. With the claim on, setting 19000 is the hold time of its button.
  The owner flag is no setting, and a reset leaves it. A reset always works, also on a record of a newer firmware. It erases two values, the product's settings and the hold time: cut between them it answers "reset only in part", and the next one finishes it.
  **Taking `INPUT_ONLY` off a field in an update makes the secret that is stored readable:** give the new field another number. An equal value writes nothing.
- **How often settings are written** (`write_budget.hpp`): each write takes one from an allowance before the flash is touched, and so does a reset, also when there is a hold time. There are 16, and one
  comes back each minute. With none left the answer is RESOURCE_EXHAUSTED, "wait: one write a minute", and the old value holds. The claim and its button never need one. What did not touch the flash
  costs nothing: an equal value, a refused one, a full store, a store that does not answer. An error in the middle of a write is paid. What is left, and how much of the minute has passed, is noted in
  bytes 64 to 71 of the retained block. So a restart by command or a crash hands out nothing, and the running time of a device that restarts or wakes often adds up (a restart without notice loses at
  most 10 s of it; the time asleep does not count). After a power loss there are 16 again. **A chip that gives fewer than 72 bytes cannot carry the note:** there a
  start has none and gets one a minute, unless the power came on or the reset pin was pulled. Tried on the simulated chip only.
- **`settings_allowed(next)`** of the application may refuse a combination that no range can say (`Settings::allow_by`): FAILED_PRECONDITION, and nothing is written. It is asked about a write, and
  at the start about what the store holds; stored values that it refuses give every setting its default. **It must allow the defaults:** a reset is not asked about and always works, and from defaults that
  are refused no single write may lead out. When two settings depend on each other, a host must write them in an order in which each step is allowed. It is not asked about setting 19000. It may run before
  `started()`, and it may read the settings but not change them. **C++ only:** an application in C is not asked.
- **Over a radio only reading is allowed** (`Reach::Radio`): any other command ends with PERMISSION_DENIED and no body, and is counted. `dev_open_radio: true` lifts the rule.
- **In Safe** the device still answers everything but the pin, analog and PWM commands; a setting can be repaired there. With the claim on and no owner it answers only `claim`, in Safe too (and what only tells, when a newer firmware wrote the owner).
- `health.store_failures` is the count of the store of the settings and the claim; without both it is 0. A new failure is also a `fault` event and a log line, at most one a minute; later failures are told together.

## Encryption

Link can protect a connection itself (Noise with a pre-shared key): both sides prove that they have the same 32 bytes, and every unit after that is encrypted. It is **off by default**.
`crypto/src/psa.c` gives Link the cryptography, from the Mbed TLS that ESP-IDF 6.1 ships, through PSA Crypto. None of it is ours. A device with a key **never falls back to a plain session**: a peer
with no key, another key or another number gets nothing.

> **What it does not give.** Whoever can read the flash can read the key: nothing here turns on flash encryption. The image, the build folder and a saved copy of the flash hold it too. The design of
> Link's protection **has had no independent review**. Use one key for one device: with a shared key, one opened device opens them all.

A project turns it on in its firmware.yaml, with `encryption:` and `key_id: N` (0 to 255), or, when it has the folder `config/`, in `config/encryption.ini`. `fw key new` makes the key. The generator writes `encryption.cmake` beside the entry, and
`tpp_fw_encryption()` of `crypto/encryption.cmake` reads it: it sets `TPP_LINK_SECURITY=1` for the whole build, because that changes the size of Link's state, and puts the key in the image through
`link_key.c` in the build folder. A build without the key file stops and names the command. Arduino is refused.

- **Random numbers.** Private keys come from the chip's generator, and only while something feeds it (see "Random numbers"). When nothing does, the handshake fails.
- **Heap.** The code here takes none after the start. PSA does, for each packet and handshake, and gives it back before the call returns. Most at once, **measured on a 64-bit computer**: 32 bytes for a packet,
  1528 for a step of the handshake. The chip will differ. An empty heap ends the session; nothing is sent plain.
- **Stack.** The task that runs the link computes the handshake. Added up from the frames in the ESP32-S3 image of `examples/build-light`: at most about 4400 bytes for the deepest path found.
  Calls through pointers are followed by hand, so this is an estimate. Keep 8192 bytes for the main task, and measure on a board before you go lower.
- **Size.** The same example over Bluetooth: the image grows from 495,936 to 584,880 bytes, and the static memory by 976 bytes.
- **Bluetooth.** A protected link needs units of at least 41 bytes, more than Bluetooth's first 23, so the phone must agree on a larger size first. Not tried over a real radio.
- **What a radio may do** does not change: `dev_open_radio` still decides whether the device service takes commands over a radio.

**State:** tested on a computer, and run on an ESP32-S3 over USB (see "What ran on a board"). **Never run over Bluetooth or against a phone.** The tests need the sources of Mbed TLS 4: `TPP_IDF_PATH` in the environment, or `-DTPP_MBEDTLS4_DIR`
(`TPP_MBEDTLS_DIR` is Link's own and means 3.6).

```sh
cmake -S firmware -B build-secure -DTPP_BUILD_TESTS=ON -DTPP_NANOPB_DIR=<nanopb> -DTPP_LINK_SECURITY=ON
cmake --build build-secure -j5 && ctest --test-dir build-secure -R 'crypto|secure' --output-on-failure
```

## Arduino

For the ESP32-S3 with arduino-esp32 4.0.0. It **compiles and links with arduino-cli; it has never run on a board.** The unchanged files of Link, this library and nanopb become Arduino libraries:
`boards/esp32s3/arduino/libraries.txt` says which file goes where, with the compiler flags, the board options and the stack of the loop task. `tests/arduino/manifest.sh` checks that file.

`hw/arduino/` holds the pins, the watch, the ADC and the PWM over the Arduino API, so a sketch can use `digitalWrite`, `analogRead` and `ledcAttach` for pins of its own. Where that API cannot keep a
promise of `tpp/hw.h`, `esp32.c` calls the chip. The store, the watchdog, the reset reason, the restart, the retained block and the RGB LED are the files of `hw/esp-idf/`, unchanged.

What a sketch must know:

- **Includes.** `tpp_link.h` and `tpp_firmware.h` come before every other header of Link or of this library: `Arduino.h` has a macro `F`, and they set it aside.
- **The line.** UART0 (GPIO 43 and 44) is Link's. `Serial` is the USB port (option USB CDC On Boot, else the build stops), and `printf` goes nowhere. The lines of the ROM and the bootloader, and the
  report of a panic, still go to UART0.
- **The store.** The core erases the store at the start when NVS finds no free page or a newer format, and the owner would be lost. `hw/arduino/start.c` prevents it. When the store does not start cleanly,
  nothing erases it, and every read and write answers IO until the next start: the owner is "unread", never "none". A store that stays full needs a person with the flash tool. To do this the file
  defines `verifyRollbackLater`, so a sketch cannot.
- **The loop.** `loop()` calls `runner.run()`, which does not return. Do not call `enableLoopWDT()`: nothing would feed it. The watchdog of this library is another one, in the RTC part of the chip.
- **The ADC.** It also feeds the random numbers of Link. Around an `analogRead` of your own call `tpp_board_entropy_disable()` and `tpp_board_entropy_enable()`.
- **PWM.** Up to 4 pins. A setup waits for the first period, up to 100 ms at 10 Hz. Another frequency for a running PWM pauses the output at its safe level for that time. A sketch that starts its own
  PWM first makes the steps of duty coarser from 39 kHz on.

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
