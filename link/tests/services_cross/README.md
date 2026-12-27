# Mixed-language test of generated services

A C device and a Kotlin host, both from the generated files of one case of protoc-gen-link, talk over UDP on 127.0.0.1. The test proves what the
same-language tests cannot: that the C runtime with the generated C service API and the Kotlin runtime with the generated Kotlin service API agree on
the table (names and schema digests), on the ids and channels of every member, on the protobuf bytes of every message, and on credit and status in a
reply stream. Two cases run, both with two services on one link (the hub of `tpp/link_hub.h` on the C side):

| Test | Case of the plugin (`tests/cases`) | Services | Names |
| --- | --- | --- | --- |
| `one_package_mixed_test` | `two_services_one_package` | `acme.thermo.v1.Thermometer` and `acme.thermo.v1.Device` | 4 |
| `two_packages_mixed_test` | `two_services_two_packages` | `acme.a.v1.Thermometer` and `acme.b.v1.Thermometer` (one short name, two packages) | 6 |

What both cases do (the numbers are in `Script.kt` of runtime-kotlin, `link/tests/twoservices`, and in `src/thermo_dev.c` here):

- The test starts the device, waits for its line `device: listening`, then starts the host, with two UDP ports that the test chose (a taken port, exit code 4
  of either program, makes it choose again). Both programs print one transcript; the test prints it whole.
- Both sides open the session: the transcript has `session open: names agreed N, schemas equal true` from each, and the `table:` lines (names count, names
  digest, schema digest) of the two programs are equal.
- The device publishes the topic `PublishReading` every 200 ms; the host takes three readings and checks their numbers.
- The host calls `ConfigureReporting` twice (1500 ms, answered with 1500 ms; 50 ms, answered with the least interval of 100 ms), replays ten stored readings
  with a consumer that waits 150 ms for each (the device must wait for credit), asks for 61 (the device refuses it from inside its start step; the host sees
  INVALID_ARGUMENT), and, in the first case, calls `ReportUptime` twice. In the second case every number of the service b is shifted by 2000, so that an
  answer of the wrong service is seen.
- The host closes the link; the device sees it, prints what it served, and both programs must exit with 0, within 30 s.

## Run

```sh
(cd ../runtime-kotlin && bazelisk build //link/tests/cross:host_one_deploy.jar //link/tests/cross:host_two_deploy.jar \
    --repo_env=ANDROID_HOME=/opt/homebrew/share/android-commandlinetools) && touch ../runtime-kotlin/bazel-bin/link/tests/cross/host_*_deploy.jar
bazelisk test //link/tests/services_cross/...
```

The Kotlin host is a deploy jar of the repository runtime-kotlin, built there (`link/tests/cross`); the C device is built here. The jar is no input of
Bazel, so the mixed tests are tagged `external` (their result is never cached) and `local` (loopback). `run_mixed.sh` finds the jar at `TPP_KOTLIN_HOST_JAR`
or at `../runtime-kotlin/bazel-bin/link/tests/cross/`, and java at `TPP_JAVA`, `JAVA_HOME` or Homebrew's openjdk@21. When the jar is missing, or older than the
sources it is built from (the Kotlin core, the UDP driver, the host and the programs, the shared codec files, and the Kotlin golden files of the case in the link
checkout), the test FAILS and prints the build command above for that jar; the command ends with `touch`, so a jar that Bazel found up to date after a source
was only touched clears the failure. `bazelisk test --test_env=TPP_CROSS_KOTLIN=skip` turns the failure into SKIPPED (exit 0, counts for nothing).

The two mixed tests need the build option `streaming` (`needs_features(["streaming"])`): the Kotlin host always replays readings over a reply stream, and the jar is built
in runtime-kotlin, so a device built with `--//link:streaming=false` would answer `StreamingUnsupported`. In such a build Bazel reports them SKIPPED and only the two golden
tests run. A host that skipped the stream member when the device's window is 0 (the transcript would say `ReplayReadings: skipped, the device has no streaming`) needs a change
in the Kotlin host of runtime-kotlin, which is another repository.

## The generated files

`golden/CASE_device/` holds copies, byte for byte, of the C files that the plugin writes for `api=service,role=device` (the case `two_services_one_package_device`
and `two_services_two_packages_device` of `plugin/tests/cases` in the link repository): the table unit `link.table.c` and `.h`, and the `.service.c` and `.service.h`
of each service. They carry the suffix `.golden` because a source file of this repository may have 200 lines at most and `Thermometer.service.c` has 298;
`golden.bzl` copies each under its real name for the compiler. `one_package_golden_test` and `two_packages_golden_test` fail when a copy differs from the golden file
in the link checkout next to this repository (and say the `cp` that fixes it); without that checkout they print a note and pass. After the generator changed, bless
its golden files and copy them again.

Hand-written: `src/pb.c` (a table-driven protobuf codec), `src/payload.h` and the `*.pb.h` (the messages and the encode and decode functions that the generated
CODEC macros take; nanopb's place), `src/thermo_dev.c` (one Thermometer of the device, generic: for the second case the build writes `a_thermo_dev.c` and
`b_thermo_dev.c` from it with other names), `src/device_run.c` (arguments, link over UDP, hub, loop, transcript) and `src/device_one.c`, `src/device_two.c`.

## What the two sides agreed on, and what differed

Nothing differed in these two cases: every number, byte and status of one side was accepted by the other. Two observations that are no disagreement: the C codec
leaves out a field with its default value (proto3), the Kotlin codec of runtime-kotlin writes every field; each reads the other's bytes. A host and a device of two
different tables (the device of the first case against the host of the second) both report `names agreed 0, schemas equal false`, which is also what the
Kotlin tests of `link/tests/twoservices` assert for a host with the table of the starter. The device sees `TPP_LINK_EV_LOST` when the host closes the link;
the transcript says `session closed (lost)`.
