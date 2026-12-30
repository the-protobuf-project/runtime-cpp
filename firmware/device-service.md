<!-- SPDX-FileCopyrightText: 2026 The Protobuf Project authors -->
<!-- SPDX-License-Identifier: Apache-2.0 -->
# The device service, encryption and Arduino

Three parts of [firmware](README.md): the standard device service that every device serves, the encryption of the link, and the build for Arduino.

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
- **The log after a restart** (`kept_log.hpp`): the last 6 Error and Warn lines are copied into the retained block from byte 72, 32 bytes each, with a check value per line. After a
  watchdog reset, a crash or any other restart but a power on, they are the first lines of the log, then `restart, reason N` (the `tpp_hw_reset` of this start). The text is cut to 18 bytes.
  A chip whose block is smaller keeps as many as fit, none below 104 bytes. Tried on the simulated chip only.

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
