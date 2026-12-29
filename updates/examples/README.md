<!-- SPDX-FileCopyrightText: 2026 The Protobuf Project authors -->
<!-- SPDX-License-Identifier: Apache-2.0 -->
# updates examples: a device and a host over UDP, with the fake platform

Two programs and a tool, built with Bazel (`bazelisk build //updates/examples:all`; they need the OpenSSL folder and the nanopb folder of `user.bazelrc`, as the tests do):

| Program | What it is |
| --- | --- |
| `updates_device` | The core of tpp_updates and the service glue on a Link over UDP on 127.0.0.1, over the **fake platform** (the fakes of the tests with their state in a file). |
| `updates_host` | The update procedure of the host (`tpp/updates/run.h`) over the same kind of Link. |
| `updates_sign` | Makes a test image and signs its manifest with the Ed25519 TEST 1 key of RFC 8032 section 7.1. |

**The signing key is public. It is printed in RFC 8032, it is in this repository, and it is for tests only.** The fake device trusts it under the key id 4294967280, a test key id (4294967280 and up are test ids; a product's key table must hold none of them). Anybody can sign for the fake device. No key of a product is made, stored or used here, and nothing here is called secure.

The platform is a fake: no real flash and no real bootloader exist, nothing is flashed. The fake bootloader learns the new image from the record of the offer, as the real one would read the header of the image. Not run on any board.

## Usage

```
updates_sign image OUT SIZE SEED
updates_sign manifest IMAGE OUT VERSION [SECURITY]      VERSION is a.b.c.d; the old image is 1.0.0.1
updates_device --port N --peer M --image-slot-size BYTES --state FILE [--profile esp|mcuboot] [--health ok|failed] [--healthy-ms N] [--trial-timeout-ms N] [--seconds S]
updates_host --port N --device M --image FILE --manifest FILE [--attempt N] [--in-trial confirm|revert|wait] [--no-apply] [--chunk N] [--timeout-s S]
```

The state file holds the flash, the journal and the bootloader's state, and it is kept as the device goes: the file is mapped and the flash of the fake device is the mapping, and the state of the fake bootloader is committed (two copies, a number and a CRC) after each call that changes it. So the device may be stopped in any way, **SIGKILL included**, and started again with the same file: it finds what a power cut at that moment would have left (the RAM of the core, the slot and the fakes is gone; the reason of the start is POWER_ON). This is the death of the process, not of the computer: a power loss of the host is not covered. The first version saved the state at exit only, so a kill left the old file. ApplyUpdate answers at once with the state READY and the device reads the slot back in its polls before it marks the trial; the host waits on the status and repeats the call (a repeat is ALREADY_ACCEPTED). When the core asks for a restart (after the read-back) the device saves the state and exits with 75; whoever runs it starts it again, as the test does.

## Lines and exit codes

The device prints lines that begin with `device: ` and the host lines that begin with `host: `. A test harness waits for them: the list is in the folder of the project's notes (programs.md) and in the header of each program. Exit codes of the device: 0 stopped, 75 restart asked (state saved), 2 usage, 4 the port is taken, 1 anything else. Exit codes of the host: 0 confirmed, 20 rolled back, 21 failed, 22 cancelled, 23 stalled, 24 unreachable, 25 refused, 26 unknown, 27 foreign, 28 ready (not applied), 29 trial (left to the caller), 2 usage, 4 the port is taken, 1 anything else.

## The test

`//updates/examples:two_process_test` runs the three programs: a whole update with the host killed (SIGKILL) when the device holds about a quarter of the image and started again (it resumes at the offset the device reports), the device that restarts into the trial and is started again, the confirm, and a second update that the host reverts (ROLLED_BACK). Then the **device** is killed with SIGKILL: in the middle of an upload of 400,000 bytes (a new host sends only what the device did not hold, and the update ends confirmed), and right after ApplyUpdate, when its record says SWITCHING (the device is started again, runs the new image on trial, and a new host confirms). At the end the device is started once more and says that it runs the confirmed 1.0.0.5 and that attempt 10 is confirmed.
