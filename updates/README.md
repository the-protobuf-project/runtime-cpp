<!-- SPDX-FileCopyrightText: 2026 The Protobuf Project authors -->
<!-- SPDX-License-Identifier: Apache-2.0 -->
# updates: firmware updates above Link, the device in C

A generic updater for a device: a signed release is offered, downloaded into the slot that is not running, checked, tried once, and kept only when it is confirmed.
This folder is the device side in C11 with a C ABI in the style of Link's public headers (`struct_size`, the caller's storage, no allocation, no globals). The design
is in docs/updates/ of the link repository (start at its README.md); the map of this folder and its checks is [docs/updates.md](../docs/updates.md). Issue runtime-cpp#17.

It depends on `link` and never the reverse. It writes no cryptography: SHA-256 and the signature check come through a function table that the application supplies.
Ed25519 with the RFC 8032 section 7.1 TEST 1 key is the TEST algorithm; no production scheme is chosen, no key is created or stored here, and nothing is called secure.
A CRC in the journal is for torn writes and is no protection against an attacker. Nothing here has run on a board; nothing is flashed.

## Folders

| Folder | What it holds |
| --- | --- |
| `include/tpp/updates/` | The public C headers (below). Every header there is public. |
| `src/` | The C sources of the core; none allocates (`tools/check_no_alloc.sh`). |
| `service/` | The glue that serves the generated service on a Link over the core (`tpp_updates_attach`); needs nanopb. |
| `host/` | The host (the updater's side) in C: the calls that wait for their answer; needs nanopb. |
| `examples/` | A device and a host over UDP on 127.0.0.1 with the fake platform, a tool that signs a manifest with the public TEST key, and the test that runs them against each other (README.md there). |
| `golden/` | Copies of the files that the Link plugin and nanopb generate for the service (`.golden`), and the libraries built from them; `regen_nanopb.sh` and `golden_test.sh` keep them equal to their sources. |
| `tests/` | The fakes (flash, store, slot, boot, clock, hooks), the OpenSSL test provider, the vector runners, the cell tests and the power-cut suite. Not shipped. |
| `BUILD.bazel`, `CMakeLists.txt`, `checks.conf` | The build, and what the checks of `tools/` read. |

## Public headers

| Header | What it declares | Built |
| --- | --- | --- |
| `codes.h` | ABI version, results, the enumerations of the proto (state, reason, decision) | yes |
| `manifest.h` | The 108-byte manifest body, its reading and writing, the version order, the checks of manifest.md section 3 (`tpp_updates_manifest_check`) | yes |
| `journal.h` | The 96-byte record, its CRC-32, newer-than, the newest valid record of a log, the effective state | yes |
| `crypto.h` | The function table of SHA-256 and the signature check, supplied by the application | yes |
| `platform.h` | The function tables: boot, slot, store | yes |
| `app.h` | Clock, hooks (precheck, health, keep awake, before reboot, on record), the confirm settings | yes |
| `core.h` | The device core: memory size, init, start, poll, and the calls of the service (offer, upload, apply, confirm, revert, cancel, status, history) | yes |
| `service.h` | The glue: attach before the link, use after connect, the turn of the loop; names no type of Link | yes (nanopb) |
| `host.h` | The host: attach, use, one call each for inspect, offer, apply, confirm, revert, cancel, history, and the upload by chunks | yes (nanopb) |
| `cpp/types.hpp`, `cpp/updates.hpp` | The C++ face: `tpp::updates::Updates`, one member for each function of core.h, the states and decisions as enum classes, `Config`; header-only, no behaviour of its own (`//updates:cpp`) | yes |
| `run.h` | The update procedure above the calls: status first, offer, upload from the offset the device reports, apply, confirm or revert; the record of the attempt and its sink | yes (nanopb) |

## Targets

| Target | What |
| --- | --- |
| `//updates` | The C core (`src/*.c`); `//updates:headers` the public headers alone. |
| `//updates/tests:manifest_vec_test` | Every case of `manifest.vec` through the codec and the OpenSSL provider; prints cases, passed and failed for each verb. |
| `//updates/tests:manifest_test`, `:codes_test` | The codec beyond the vectors (exactly 108 bytes, the order of versions); the numbers against Link's codes. |
| `//updates/tests:journal_vec_test` | Every case of `journal.vec` through the record functions. |
| `//updates/tests:journal_test` | The cell tests for the record: every byte flipped, a cut at every length 0 to 96, a later layout, an unknown state, the CRC check value. |
| `//updates/tests:store_test` | The strict rules of the fake flash; a ring wrapped twice with a cut at every operation of every append; the history of 8, 4 and 32; the blob. |
| `//updates/tests:fake`, `:fake_dev` | The fake flash, the power cut that numbers its operations, the fake store over them; the fake device: boot (three profiles), slot, clock, hooks. |
| `//updates/tests:fake_test` | The three boot profiles through a trial (confirm, and a reset that reverts), the slot's rules, the flags that make mark_trial fail, a cut at a boot call. |
| `//updates/tests:crypto_test` | The provider through the table: FIPS 180 SHA-256 (also in pieces of 1 KiB), RFC 8032 section 7.1 TEST 1 and 2, the answers of verify. |
| `//updates/tests/scen:scen`, `:core_test`, `:calls_test` | The updater, the invariants of tests.md section 2 and the scenarios; every scenario on the ESP-IDF and MCUboot profiles; the calls one by one (repeats, refusals, history, floor). |
| `//updates/tests/scen:offer_test` | The repeated offer of service.md section 5: the same attempt_id and manifest after CONFIRMED, ROLLED_BACK and FAILED (ALREADY_ACCEPTED with the state, chunk_size 0, also with a BUSY precheck and after a restart, nothing written), the same id with another manifest (`TPP_UPDATES_E_ALREADY_EXISTS`, the status ALREADY_EXISTS in the glue), an attempt of the history, and a new id that runs a rolled-back or failed image again. |
| `//updates/tests/scen:loop_test` | A bootloader that never reverts a trial (the core restarts once, not for ever) and scenario 12 (a cut in the download: offset 0 after the restart on a slot that cannot resume, more on one that can). |
| `//updates/tests/scen:powercut_test` | The power-cut suite of tests.md section 3: a cut at every durable operation in BEFORE, three TORN forms and AFTER, a restore and the invariants after each, the run to its end; each run is bounded in steps and in restarts and the suite stops after 100 failures. |
| `//updates/service:service_test` | The glue over the rig (the fake device, a Link on each end, a wire in memory): the unary calls, a repeated offer, the same id with another manifest (the status ALREADY_EXISTS), a gap (OUT_OF_RANGE), a repeated chunk, the precheck as an answer, a flash that takes 50 ms (credit follows the write, no BUSY), UNAVAILABLE while chunks are staged, the history, the topics. |
| `//updates/host:host_test` | Tests.md section 4 over the rig: a whole update (trial, confirm), a lost reply and a lost request at every call (a 0.6 s and a 7 s loss), the session cut after every third unit of each side with units of 128 bytes (inside a chunk too), a reset in the trial while nobody is connected, a revert; after each run the host's outcome and the device's state must say the same; one count line. |
| `//updates/examples:two_process_test` | Three programs against each other over UDP: an update with the host killed in the middle and started again (it resumes at the offset the device reports), the device restarted into the trial, the confirm, a second update that is reverted (ROLLED_BACK); then the device itself killed with SIGKILL in the middle of an upload and right after ApplyUpdate (its state file is kept as it goes, so a kill leaves what a power cut would), started again, and the update ends confirmed. |
| `//updates/tests/cpp:face_test` | Scenarios 1, 6, 9 and 11 of tests.md section 3 driven by the C updater and by an updater written against `tpp::updates::Updates`, with `tests/rec` between the core and the six platform tables: the same end and the same sequence of calls (927, 992, 322 and 40 calls). |
| `//updates/tests/rig:rig` | The rig: both ends over a memory pair with a seeded bad link, a blackout of one direction, a restart of the device, a cut of the session, a slow core. |
| `//updates/golden:*_golden_test` | The copies of the generated files equal the golden files of the plugin in the link checkout (a note, not a failure, without the checkout). |
| `//updates/tests:openssl_crypto`, `:vec` | The test provider (SHA-256, Ed25519), and the reader of the vector files. |

## Status

| Part | Status |
| --- | --- |
| The manifest and the journal | Every case of `manifest.vec` (314) and `journal.vec` (271) passes |
| The device core | Built. The power-cut suite cuts the power at every durable operation and finds no broken invariant |
| The host in C | Built. An update, a killed host, a killed device, a confirm and a revert run between two programs over UDP |
| The C++ face | Built. The same scenarios give the same calls as the C core |
| Hosts in other languages | Kotlin, Swift, [Go](https://github.com/the-protobuf-project/runtime-go) and [Rust](https://github.com/the-protobuf-project/runtime-rs), each in the folder `updates` of its runtime |
| The adaptors for ESP-IDF and Zephyr | Source only: syntax-checked, not linked or run ([README](adaptors/README.md)) |
| A board | Not tried |
