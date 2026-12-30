<!-- SPDX-FileCopyrightText: 2026 The Protobuf Project authors -->
<!-- SPDX-License-Identifier: Apache-2.0 -->
# Mixed-language test of generated services

A C program and a Kotlin program, both from the generated files of one case of protoc-gen-link, talk over UDP on 127.0.0.1, in both directions: a C device
with a Kotlin host, and a Kotlin device with a C host. The test proves what the same-language tests cannot: that the C runtime with the generated C service API
and the Kotlin runtime with the generated Kotlin service API agree on the table (names and schema digests), on the ids and channels of every member, on the
protobuf bytes of every message, and on credit and status in a reply stream, whichever side calls and whichever side serves. Two cases run, both with two
services on one link (the hub of `tpp/link_hub.h` on the C side), each in both directions:

<p align="center"><img src="../../../docs/assets/services-cross.svg" alt="A C device and a Kotlin host, and a Kotlin device and a C host, talk over UDP on 127.0.0.1 from the generated services of one case." width="900"></p>

| Test | C side | Kotlin side | Case of the plugin (`tests/cases`) | Services | Names |
| --- | --- | --- | --- | --- | --- |
| `one_package_mixed_test` | device | host (`host_one`) | `two_services_one_package` | `acme.thermo.v1.Thermometer` and `acme.thermo.v1.Device` | 4 |
| `two_packages_mixed_test` | device | host (`host_two`) | `two_services_two_packages` | `acme.a.v1.Thermometer` and `acme.b.v1.Thermometer` (one short name, two packages) | 6 |
| `one_package_host_mixed_test` | host | device (`device_one`) | `two_services_one_package` | as above | 4 |
| `two_packages_host_mixed_test` | host | device (`device_two`) | `two_services_two_packages` | as above | 6 |
| `one_package_golden_test`, `two_packages_golden_test` | device | | the cases with `_device` | the copies in `golden/` equal the plugin's golden files | |
| `one_package_host_golden_test`, `two_packages_host_golden_test` | host | | the cases with `_host` | the same for the host files | |

What every test does (the numbers are in `Script.kt` of runtime-kotlin, `link/tests/twoservices`, and in `src/thermo_dev.c` and `src/thermo_host.c` here;
the device program is `DeviceProgram.kt` in Kotlin and `thermo_dev.c` in C, the host program `HostProgram.kt` and `thermo_host.c`):

- The test starts the device, waits for its line `device: listening`, then starts the host, with two UDP ports that the test chose (a taken port, exit code 4
  of either program, makes it choose again). Both programs print one transcript; the test prints it whole. The same bound of 30 s holds for each program.
- Both sides open the session: the transcript has `session open: names agreed N, schemas equal true` from each, and the `table:` lines (names count, names
  digest, schema digest) of the two programs are equal.
- The device publishes the topic `PublishReading` every 200 ms; the host takes three readings (the C host the first three after its turn with that service began)
  and checks their numbers.
- The host calls `ConfigureReporting` twice (1500 ms, answered with 1500 ms; 50 ms, answered with the least interval of 100 ms), replays ten stored readings
  with a consumer that waits 150 ms for each (the device must wait for credit; the C host polls its services only every 150 ms, steps the link again after a poll
  that did something (generator.md 12.9), and fails when the replay took less than a second), asks for 61 (the device refuses it from inside its start step; the host sees
  INVALID_ARGUMENT), and, in the first case, calls `ReportUptime` twice. In the second case every number of the service b is shifted by 2000, so that an
  answer of the wrong service is seen.
- The host closes the link; the device sees it, prints what it served, and both programs must exit with 0, within 30 s. The C host goes through the services one
  after the other (the second Thermometer of the second case starts when the first is over), as the Kotlin host does; a reply or a message that differs from the
  script ends it with `host: MISMATCH: ...` and exit code 1, the Kotlin device ends with the same word when the session agreed on another table.

## Run

```sh
link/tests/interop/scripts/build_kotlin_jars.sh   # builds the four jars (and the other Kotlin jars) in ../runtime-kotlin, copies them to .kotlin-jars with a stamp each
bazelisk test //tests/services_cross/...
```

The Kotlin host and the Kotlin device are deploy jars of the repository runtime-kotlin, built there (`link/tests/cross`); the C programs are built here. The jar is no input of
Bazel, so the mixed tests are tagged `external` (their result is never cached) and `local` (loopback). `run_mixed.sh C_SIDE PROGRAM JAR NAMES CASE MEMBER...` (C_SIDE is `device` or `host`) finds the jar at `TPP_KOTLIN_HOST_JAR`
or at `.kotlin-jars/` of this repository (`TPP_KOTLIN_JARS`), and java at `TPP_JAVA`, `JAVA_HOME` or Homebrew's openjdk@21. When the jar is missing, has no stamp, or was built from other sources than those there now
(the Kotlin core, the UDP driver, the main and the program of its side, the shared codec files, and the Kotlin golden files of the case in the
link checkout; a digest of their content, never their time stamps: see the README of `link/tests/interop`), the test FAILS and prints the command above. Nothing turns that failure into a skip; without the flag `--@tpp_runtime_cc.link//bazel/external:kotlin_jars=FOLDER` Bazel skips the test (SKIPPED in the summary).

The four mixed tests need the build option `streaming` (`needs_features(["streaming"])`): the host always replays readings over a reply stream, and the other
program is fixed (a jar built in runtime-kotlin, or the C program of the other direction), so a C side built with `--@tpp_runtime_cc.link//:streaming=false` would answer or get
`StreamingUnsupported`. In such a build Bazel reports them SKIPPED and only the four golden tests run. A host that skipped the stream member when the device's window is 0 (the transcript would say `ReplayReadings: skipped, the device has no streaming`) needs a change
in the Kotlin host of runtime-kotlin, which is another repository.

## The generated files

`golden/CASE_device/` and `golden/CASE_host/` hold copies, byte for byte, of the C files that the plugin writes for `api=service,role=device` and `role=host` (the cases
`two_services_one_package_device` and `_host`, `two_services_two_packages_device` and `_host` of `plugin/tests/cases` in the link repository): the table unit
`link.table.c` and `.h` (equal in the device and the host case, byte for byte), and the `.service.c` and `.service.h` of each service. They carry the suffix `.golden` because a source file of this repository may have 200 lines at most and `Thermometer.service.c` has 298;
`golden.bzl` copies each under its real name for the compiler. `one_package_golden_test`, `two_packages_golden_test` and the two `_host_golden_test` fail when a copy differs from the golden file
in the link checkout next to this repository (and say the `cp` that fixes it); without that checkout they print a note and pass. After the generator changed, bless
its golden files and copy them again.

Hand-written: `src/pb.c` (a table-driven protobuf codec), `src/payload.h` and the `*.pb.h` (the messages and the encode and decode functions that the generated
CODEC macros take; nanopb's place), `src/thermo_dev.c` (one Thermometer of the device, generic: for the second case the build writes `a_thermo_dev.c` and
`b_thermo_dev.c` from it with other names), `src/device_run.c` (arguments, link over UDP, hub, loop, transcript) and `src/device_one.c`, `src/device_two.c`. The host has the same parts: `src/thermo_host.c` (one Thermometer
of the host as a state machine, because C has no coroutine: topic, ConfigureReporting twice, the replay with the slow consumer, the replay of 61, with the two calls in `src/thermo_host_calls.c`; its variants
`a_thermo_host.c` and `b_thermo_host.c`, and `a_thermo_host_calls.c` and `b_thermo_host_calls.c`, are written by the build the same way), `src/host_run.c` (the loop, with the poll that is due only every 150 ms during a
replay) and `src/host_one.c`, `src/host_two.c`. `host_cases.bzl` declares the targets of the host direction, so that `BUILD.bazel` stays within 250 lines.

## What the two sides agreed on, and what differed

Nothing differed in these two cases, in either direction: every number, byte and status of one side was accepted by the other. Two observations that are no disagreement: the C codec
leaves out a field with its default value (proto3), the Kotlin codec of runtime-kotlin writes every field; each reads the other's bytes. A host and a device of two
different tables (the device of the first case against the host of the second) both report `names agreed 0, schemas equal false`, which is also what the
Kotlin tests of `link/tests/twoservices` assert for a host with the table of the starter. The C device sees `TPP_LINK_EV_LOST` when the host closes the link;
the transcript says `session closed (lost)`; the Kotlin device sees the state leave `Open` and says `session closed`. A C host that takes its replay items every 150 ms
receives ten items in about 1450 ms from the Kotlin device (window 1: one GRANT for each item), so the credit and the step-again rule work against a Kotlin sender too.
