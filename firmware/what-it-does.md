<!-- SPDX-FileCopyrightText: 2026 The Protobuf Project authors -->
<!-- SPDX-License-Identifier: Apache-2.0 -->
# What the firmware does

What [firmware](README.md) does for an application, part by part.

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
