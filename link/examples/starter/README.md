# Starter device (C)

The device side of the starter service [`acme.thermo.v1.Thermometer`](https://github.com/the-protobuf-project/link/tree/main/examples/starter): from the proto to a running device, as a
program on a computer and as an ESP32-S3 firmware. The device keeps a ring of its last 60 readings, publishes one every interval (topic `PublishReading`), serves
`ConfigureReporting` (a call that sets the interval) and serves `ReplayReadings` (a server stream that sends the ring, oldest first). It is C11, with no heap. The messages and their codecs are [nanopb](#nanopb)'s (zlib licence, not part of this repository). Copy this folder when
you start a service of your own: [what to change](#your-own-service) is at the end.

<p align="center"><img src="../../../docs/assets/starter-pipeline.svg" alt="One thermo.proto makes the service API with protoc-gen-link and the messages with nanopb; the C device and the C++ device join them, and each runs on a computer or as ESP32-S3 firmware." width="900"></p>

## C or C++

The starter has two devices for the one proto: the C device of this folder (`device.c`) and the C++ device of [`cpp/`](cpp) (`cpp/device.hpp`). Both are the same program in the sense that matters
to a host: the same service `acme.thermo.v1.Thermometer`, the same table (3 names, digest `0xf96d1da9`, schema digest `0x2dd3c53d`), the same ring of 60 readings, the same bounds and answers of `ConfigureReporting`
and `ReplayReadings`, and the same bytes for every message (both devices use nanopb's messages and the adapter's codecs; `cpp/codec_test.cc` checks the bytes against what `protoc --encode` writes). One host serves both: the C host
(`starter_host_test`) and the Kotlin host of runtime-kotlin pass against either, with the same script (`run_computer_test.sh`, `run_starter_cross.sh`) and the same `device: ...` lines.

| | C device | C++ device |
| --- | --- | --- |
| Folder | this one | [`cpp/`](cpp) |
| Language | C11, no heap | C++20, no heap, no exceptions, no RTTI |
| Generated files (`api=service`) | `thermo.service.c` and `.h`, `link.table.c` and `.h` (target `c`) | `thermo.service.hpp`, `link.table.hpp` (target `cpp`), as copies with `.golden` |
| Messages and codec | nanopb's `thermo.pb.h` (copy in `golden/starter_nanopb/`), `codecs.h`: `TPP_LINK_NANOPB_DEFINE` | the same messages, `cpp/payload.hpp`: aliases and `TPP_LINK_NANOPB_CODEC_FOR` (`CodecFor<T>`) |
| The device | `device.c` over `thermo_link_*` functions | `cpp/device.hpp` over `Thermometer::Use(...)` and its ports |
| Program on a computer | `starter_device` | `starter_device_cpp` |
| Firmware | [`esp32s3/`](esp32s3) | [`cpp/esp32s3/`](cpp/esp32s3) |

**How to choose.**

- *Toolchain.* The C device needs a C11 compiler and nothing else. The C++ device needs C++20 (`<span>`, concepts, designated initialisers) with exceptions and RTTI off: the GCC 15 of ESP-IDF 6.1 builds it, an older
  vendor toolchain may not. If your project has no C++ runtime or no C++ compiler, take C.
- *Size.* Measured with `build.sh` (ESP-IDF 6.1.0, `xtensa-esp32s3-elf-gcc` 15.2.0, bytes, never flashed, images by `esptool elf2image`): the code is the same size to within 0.2 percent, and the C++ device needs less static RAM,
  because `Storage<kLimits>` is sized from the limits at compile time where the C device gives the link 8,192 bytes. Each project is in two rows: the codec by hand (`pbc.c` and `codec.hpp`, runtime-cpp commit 9c2d259, measured on
  2026-12-27) and nanopb (commit f3e7203, the same day, `verify-boards.sh` as above):

  | Project | Codec | text | data | Static RAM | Of which Link | Image (`elf2image`) |
  | --- | --- | --- | --- | --- | --- | --- |
  | `starter-bluetooth-c` | by hand | 364,943 | 90,228 | 32,652 | 28,422 | 455,280 |
  | | nanopb | 370,799 | 90,956 | 32,652 | 28,422 | 461,872 |
  | `starter-bluetooth-cpp` | by hand | 365,831 | 90,056 | 29,756 | 26,101 | 456,000 |
  | | nanopb | 371,439 | 90,912 | 29,756 | 26,101 | 462,464 |
  | `starter-udp-c` | by hand | 641,496 | 125,604 | 49,360 | 24,668 | 751,920 |
  | | nanopb | 647,232 | 126,324 | 49,360 | 24,668 | 758,368 |
  | `starter-udp-cpp` | by hand | 642,628 | 125,432 | 43,696 | 22,494 | 752,880 |
  | | nanopb | 648,132 | 126,280 | 43,696 | 22,494 | 759,232 |

  nanopb adds 6,352 to 6,592 bytes to an image. Of that, **nanopb's own library** (`pb_common`, `pb_encode`, `pb_decode`, what the linker kept) is 6,074 bytes over Bluetooth and 6,070 over UDP, 92 to 96 percent of the growth; its two generated
  message files (`thermo.pb.c`, `duration.pb.c`) are 300; what is left of text plus data, between -18 and +210 bytes, is the adapter's code and the `has_` flags, less the 759 bytes of the hand-written `pbc.c` (as an object file, before the linker dropped what was unused).
  Static RAM does not change: nanopb has none of its own, and the `has_` flag of a nested message fits in the padding of the struct (a `Reading` is 24 bytes on the ESP32-S3 either way). "Of which Link" counts only `libtpp_link*.a`, so it does not move.
  The stack that `pb_encode` and `pb_decode` use was not measured. The Wi-Fi and Bluetooth stacks are most of every image. The size table under [Build for the ESP32-S3](#build-for-the-esp32-s3) has the C rows of the same run.
- *What the C++ layer adds.* Typed ports: the generated `Thermometer` gives `PublishReading().Send(T, now)`, `ConfigureReporting().Serve(handler)` and `ReplayReadings().Serve(handler)`, a handler has the types
  of the proto, and the side that the role does not have is a compile error. One handler with a `Step` (`Start`, `Failed`, `Ended`, `Ready`) for a stream in place of a struct of callbacks; the C++ replay, like the C one, is sent from `Start` and `Ready` and no loop polls for it (a publish that found no room is still tried again at the next turn, within 20 ms: a topic has no credit and so no `Ready`). No clock in the handlers and
  sends: the link keeps the time of its latest entry point. Kept replies in the link (`Limits::parked`, 2 for the starter: 44 bytes each on a 32-bit target, so that a unary reply and the end of the replay can wait together): a reply that the core refuses for the position of the channel is kept and sent at the next `CanSend`, where
  the C device answers `BUSY` and the host sends the request again after 100 ms. A `Storage<Limits>` that holds everything the link needs, checked by `static_assert`.
- *What the C layer adds.* The hub: several services on one link, with an event hook of the application beside theirs (the C++ `on_event` is one handler). Slots and memory that you size yourself
  (`tpp_link_conn_memory_size`), and a plain C ABI for a toolchain or a language that cannot take C++.

**Build and run, on a computer** (from the root of this repository; the C++ device takes the same arguments and prints the same lines):

```sh
bazelisk build //link/examples/starter:starter_device //link/examples/starter/cpp:starter_device_cpp
bazel-bin/link/examples/starter/starter_device 4000 4001 [SECONDS]             # C
bazel-bin/link/examples/starter/cpp/starter_device_cpp 4000 4001 [SECONDS]     # C++
bazelisk test //link/examples/starter:computer_test //link/examples/starter/cpp:computer_test   # the C host against each device, about 17 s each
bazelisk test //link/examples/starter:cross_test //link/examples/starter/cpp:cross_test         # the Kotlin host against each device (the jar: see below)
```

**Build and run, on the ESP32-S3** (ESP-IDF 6 set up and the folder of nanopb in `TPP_NANOPB_DIR`; Bluetooth is the default, UDP over Wi-Fi is the second file, the SSID and the peer are set in `idf.py menuconfig`):

```sh
(cd link/examples/starter/esp32s3     && idf.py -DTPP_NANOPB_DIR=/path/to/nanopb set-target esp32s3 build)    # C, Bluetooth; add -D SDKCONFIG_DEFAULTS="sdkconfig.defaults;sdkconfig.udp" for UDP
(cd link/examples/starter/cpp/esp32s3 && idf.py -DTPP_NANOPB_DIR=/path/to/nanopb set-target esp32s3 build)    # C++, the same two choices
TPP_NANOPB_DIR=/path/to/nanopb bash link/platforms/boards/esp32s3/build.sh OUTPUT_DIRECTORY   # all four, offline: starter-{bluetooth,udp}-{c,cpp}
```

**What a host can see of the difference.** Nothing that a host of the starter reads. The banner line says `starter_device_cpp (C++, runtime-cpp)`; the uptime of a reading counts from the start of the
device in `Start`, a few milliseconds after the C device's `device_setup`; and the two answer a collision of simultaneous calls differently, as above (no test makes one). The refusals carry
no payload in either device. The tests of both pass with the same expectations.

## nanopb

The two devices and the C host use [nanopb](https://github.com/nanopb/nanopb) for the messages and the wire format, through the nanopb adapter of this repository (`link/adapters/nanopb`, which turns nanopb's `pb_encode` and `pb_decode` into the
`tpp_link_codec` of C and the `CodecFor<T>` of C++).

| | |
| --- | --- |
| Version | 0.4.9.3 tested (commit 93550bb52a62) |
| Licence | zlib |
| In this repository? | No. It is not vendored, no file of nanopb is copied here, and nothing is downloaded: each build is given the folder of a checkout. What is here is what nanopb's generator wrote for `thermo.proto` (`golden/starter_nanopb/`), which is generated code, not the library |
| Bazel | the line `common --repo_env=TPP_NANOPB_DIR=/path/to/nanopb` in the ignored `user.bazelrc` of this checkout (or `--repo_env=TPP_NANOPB_DIR=...` on the command line) |
| ESP-IDF | `TPP_NANOPB_DIR`, as an environment variable or as `idf.py -DTPP_NANOPB_DIR=/path/to/nanopb`; `build.sh` takes the variable, or else the folder that `user.bazelrc` gives Bazel, so one setting serves both |
| Not given | Bazel skips the targets that need it and says so (below); a project of the board fails at CMake with a message that names nanopb, its licence and its source |

**Without a nanopb folder** `bazelisk test //...` still passes, with the message "starter: nanopb SKIPPED, no nanopb folder was given ...". These do not run: `//link/examples/starter:computer_test` and `:cross_test`, `//link/examples/starter/cpp:computer_test`,
`:cross_test`, `:codec_test` and `:replay_stall_test`, and the programs, the host and the libraries under them. These still run: `device_golden_test` and `host_golden_test` of the two folders (the generated service files) and `nanopb_golden_test` (the copies of
nanopb's files against the golden files of the adapter, and the options file against the plugin's), and `nanopb_skipped_test`, which prints what was skipped. The adapter's own tests are skipped the same way (`//link/adapters/nanopb:skipped_test`).

**What the code does with nanopb's structs.** nanopb makes a C struct for each message, with C names (`acme_thermo_v1_Reading`). A nested message of proto3 has a flag `has_NAME`: the encoder writes the field only when the flag is true, and the decoder sets it. The
devices and the host set it on every nested message they send (`has_reading`, `has_interval`, `has_uptime`), so the bytes are those of the codec by hand, which always wrote a nested message. `codecs.h` holds the lines that fill the generated `thermo_link_codecs` with the
adapter's codecs, `duration.h` the `Duration` helpers, and `cpp/payload.hpp` the C++ aliases (`acme::thermo::v1::Reading` for `acme_thermo_v1_Reading`) and the `CodecFor<T>` lines. The steps from the proto to these files, with every command, are in
[`docs/nanopb.md`](https://github.com/the-protobuf-project/link/blob/main/docs/nanopb.md) of the link repository.

## The files

| File | What it is |
| --- | --- |
| `golden/starter_device/`, `golden/starter_host/` | The files that `protoc-gen-link` writes for the starter, one run for each role, as copies with the suffix `.golden`: the service API (`thermo.service.h` and `.c`), the flat layer under it (`thermo.link.h` and `.c`, which the programs do not use) and the table unit (`link.table.h` and `.c`). Not hand-written; the suffix keeps them out of the 200-line limit, and `golden.bzl` gives them their real names for the compiler |
| `golden_test.sh` | The test that fails when a copy differs from the golden file of the plugin in the link checkout next to this repository (and prints the `cp` that fixes it) |
| `golden/starter_nanopb/` | What nanopb's generator writes for the starter, as copies with the suffix `.golden`: `acme/thermo/v1/thermo.pb.h` and `.c` (the messages), `google/protobuf/duration.pb.h` and `.c`, and `acme/thermo/v1/thermo.options` (the options file that `protoc-gen-link` writes with `target=nanopb`; it has only comments, because no message of the starter has a string, bytes or repeated field). The generated service header includes `acme/thermo/v1/thermo.pb.h` by this name; `nanopb.bzl` gives the copies their real names. Shared by the C and the C++ device |
| `nanopb_golden_test.sh` | The test that fails when a copy of nanopb's files differs from the golden file of the same name in `link/adapters/nanopb/tests/golden/starter`, or the options copy from the plugin's golden file in the link checkout |
| `regen_nanopb.sh` | Runs nanopb's generator again and compares its files with the copies, byte for byte: `regen_nanopb.sh NANOPB_DIR PYTHON` (`--update` replaces the copies; without the folder and the python it says SKIPPED and compares nothing) |
| `nanopb.bzl`, `nanopb_skipped.sh` | The Bazel side: the copies, the library `:payloads`, `nanopb_golden_test`, and the skip when no nanopb folder is given |
| `codecs.h` | The lines that join the generated service API to nanopb: `TPP_LINK_NANOPB_DEFINE` for each of the five payload types and the `thermo_link_codecs` struct, for `device.c` and `host_link.c` |
| `duration.h` | `duration_ms` and `duration_of_ms` over nanopb's `google_protobuf_Duration` |
| `device.h`, `device.c` | The device: the ring, the publishing, the two served members. It calls no platform function: the clock, the temperature and the notes are hooks in `device_config` |
| `ramp.h`, `ramp.c` | The temperature source of both builds: a deterministic ramp from 10.00 degrees upward |
| `report.h`, `report.c` | The lines of the transcript (`device: ...`): the application's own event hook and the hook of the device's notes |
| `main_posix.c` | `starter_device`, the device on a computer, over UDP on 127.0.0.1 |
| `host.h`, `host_link.c`, `host_phases.c`, `host_test.c` | `starter_host_test`, a host in C (from the `starter_host` copies) that checks the device phase by phase |
| `run_computer_test.sh` | `computer_test`: the device and the C host over UDP, no Kotlin |
| `run_starter_cross.sh` | `cross_test`: the device and the Kotlin host of runtime-kotlin over UDP |
| `cross_kotlin.bzl` | the macro of `cross_test` of the C and the C++ starter: the device against the Kotlin host jar (`run_starter_cross.sh`); skipped by Bazel while `--//tools/external:kotlin_jars` is empty |
| `run_starter_go_cross.sh`, `cross_go.bzl` | `cpp:cross_go_c_test` and `cpp:cross_go_test`: the C device and the C++ device against the Go host `starter_host` of runtime-go over UDP, the same lines as the C host; the binary is the flag `--//tools/external:starter_go_host=PATH` (the test gets `TPP_STARTER_GO_HOST`), empty it is skipped by Bazel (SKIPPED in the summary), stale it fails with the `go build` command |
| `run_starter_rust_cross.sh`, `cross_rust.bzl` | `cpp:cross_rust_c_test` and `cpp:cross_rust_test`: the C device and the C++ device against the Rust host (the example `starter_host` of runtime-rs) over UDP, the same lines; the binary is the flag `--//tools/external:starter_rust_host=PATH` (the test gets `TPP_STARTER_RUST_HOST`), the sources for its freshness by `TPP_RUST_SOURCES` (the Cargo workspace folder); empty it is skipped by Bazel (SKIPPED in the summary), missing or stale it fails with the `cargo build` command |
| `run_starter_cross_common.sh` | What the two scripts above share: the run of the device and the host on two ports and the check of the transcript, line by line |
| `esp32s3/` | The ESP-IDF project of the firmware: `main/main.c`, the Wi-Fi bring-up, Kconfig, the two `sdkconfig` files and `nanopb.cmake` (the nanopb folder, for this project and for `cpp/esp32s3`) |
| `BUILD.bazel`, `golden.bzl` | The targets |

## What the device does

| Member | Behaviour |
| --- | --- |
| `PublishReading` (topic) | Takes a reading every interval (500 ms at the start), keeps it in the ring and publishes it while the session is open. The reading is the temperature in hundredths of a degree and the uptime. |
| `ConfigureReporting` (call, 2 s) | Sets the interval and answers with the one in use. An interval below 100 ms is made 100 ms (the answer says so); none, or above 60 s, is `INVALID_ARGUMENT`. The new interval counts from the answer. |
| `ReplayReadings` (server stream, 10 s) | Sends the last `count` readings, oldest first, then ends with OK. `count` must be 1 to 60, else `INVALID_ARGUMENT`; a ring that holds fewer readings sends what it holds. The readings are copied when the replay starts, so the ring may go on while a slow host takes its time. One replay at a time: a second request is answered BUSY and the host sends it again. When the host has no credit the send says `WOULD_BLOCK`; the generated `ready` step then runs once, after the credit has come back, and sends the rest: the device does not retry on a timer. The end of the call (`finish_`) has a place of its own to wait in: the C service keeps it in the slot of the call, so it is never refused for room; the C++ layer keeps it in one of the `Limits::parked` entries, and when none is free it answers `WouldBlock` and runs `Step::Ready` at the next `CanSend`, which sends it again (`cpp/replay_stall_test.cc` runs both devices with a lost acknowledgement that keeps a `ConfigureReporting` reply at the moment of the finish: the replay ends OK in 6 to 11 turns). The `ended` step (cancelled, deadline passed, session lost) frees the state. |

The temperature source is the hook `device_config.temperature`. Both builds use the ramp of `ramp.h` (10.00, 10.01, ... up to 149.99, then 10.00 again): the ESP32-S3 board code of this
repository has no hook for the chip's own temperature sensor, so the firmware does not read it either. Replace `ramp_temperature` in `main.c` for a real sensor.

## Generate the files again

The commands of the starter in the link repository ([`examples/starter/README.md`](https://github.com/the-protobuf-project/link/tree/main/examples/starter)) with `api=service`, the target `c`, and the role of each side. From a
checkout of link next to this repository, with the plugin built (`cd plugin && cargo build --release`) and kiln on the PATH:

```sh
cd ../link/examples/starter
for role in device host; do
  PATH=<the plugin's target/release>:$PATH kiln --emit=link=/tmp/gen/$role -I proto \
      -C link.target=c -C link.api=service -C link.role=$role -C link.config=link.yaml proto
done
```

Copy each file of `/tmp/gen/ROLE` into `golden/starter_ROLE/` with the suffix `.golden` (the six C files: `link.table.c` and `.h`, and `acme/thermo/v1/thermo.service.c`, `.h`, `thermo.link.c` and `.h`).
These are the files of the cases `starter_device` and `starter_host` of the plugin (`plugin/tests/cases`), and the copies here were checked equal to a fresh run of the commands above.
`device_golden_test` and `host_golden_test` compare them with the golden files; without the link checkout they print a note and pass.

The nanopb files are made from the same proto, with the plugin's options file, by `regen_nanopb.sh` (it needs the nanopb folder and a python with the `protobuf` package; `docs/nanopb.md` of link has the commands one by one):

```sh
regen_nanopb=link/examples/starter/regen_nanopb.sh
TPP_LINK_PLUGIN=<the plugin's target/release>/protoc-gen-link $regen_nanopb NANOPB_DIR PYTHON   # PASS: the 4 files of nanopb and the options file equal their copies
```

## Build and run on a computer

Needs nanopb: put `common --repo_env=TPP_NANOPB_DIR=/path/to/nanopb` in `user.bazelrc` ([nanopb](#nanopb) above; without it the targets below are skipped). From the root of this repository:

```sh
bazelisk build //link/examples/starter:starter_device
bazel-bin/link/examples/starter/starter_device 4000 4001 [SECONDS]
```

`starter_device LOCAL_PORT REMOTE_PORT [SECONDS]` binds UDP port LOCAL_PORT on 127.0.0.1, sends to REMOTE_PORT, and prints what it does in lines that begin with `device: `. It runs
until SIGINT or SIGTERM, or for SECONDS, and exits with 0 (2 usage, 4 the port is taken, 1 anything else). Any host that speaks the table of the starter can use it: the Kotlin host
(below), or the C host of the test, started with the two ports the other way round (`bazel-bin/link/examples/starter/starter_host_test 4001 4000`).

The test that needs no Kotlin:

```sh
bazelisk test //link/examples/starter:computer_test --test_output=all    # about 8 s
```

`starter_host_test` has the phases below, and the script `run_computer_test.sh` then checks the lines of both programs. The host passes when it has seen: the session open with 3 names
agreed and equal schemas; 3 readings, in the order of the ramp; `ConfigureReporting` of 100 ms answered 100 ms and the readings then arriving every 100 ms; 50 ms answered 100 ms; 61 s refused; the
10 readings of a replay, in order, taken by a consumer that takes one every 150 ms (the device must wait for credit); a count of 61 and of 0 refused with `INVALID_ARGUMENT`; a replay
cancelled by the host after the device offered its first item, which reaches the `ended` step of the device with status 1, and a replay after it that works; a replay whose consumer is too slow to finish
in the deadline that the host gives the call (1.5 s, the `deadline_ms` argument of `thermo_link_replay_readings`; the method's default is 10 s), which ends on the host with status 4 (`DEADLINE_EXCEEDED`) and on the device with status 4 or 1 (see below), and a replay after it that works. The transcript (shortened to a line for each phase):

```text
host: session open: names agreed 3, schemas equal true
device: session open: names agreed 3, schemas equal true
host: PublishReading: 3 readings, 1001 to 1003 in order
host: ConfigureReporting: asked 100 ms, answered 100 ms, status 0
host: ConfigureReporting: readings now arrive every 101 ms (was 500 ms)
host: ReplayReadings: 10 items in order, 1006 to 1015, consumer slower than the device (150 ms an item), status 0
host: ReplayReadings: count 61 refused, status 3 (INVALID_ARGUMENT), 0 items
host: ReplayReadings: cancelled after the device offered an item, status 1 (CANCELLED)
device: acme.thermo.v1.Thermometer.ReplayReadings ended: status 1 (cancelled)
host: ReplayReadings: after the cancel, 5 items in order, 1039 to 1043, status 0
host: ReplayReadings: deadline passed after 1500 ms, status 4 (DEADLINE_EXCEEDED), 3 items taken
device: acme.thermo.v1.Thermometer.ReplayReadings ended: status 4 (deadline exceeded)   <- or status 1 (cancelled), see below
host: ReplayReadings: after the deadline, 3 items in order, 1056 to 1058, status 0
host: all 8 phases passed
```

#### What the device sees when the host's deadline passes

The `ended` step of the device reports status 4 (deadline exceeded) in one run and status 1 (cancelled) in another, and both are right. By section 7.4 of `spec.md` (the Link specification) the caller counts the deadline from the moment it issues the call and, at expiry, completes the call with `DEADLINE_EXCEEDED` and sends a CANCEL; the callee counts from the delivery of the REQUEST, with the remaining time the REQUEST carried. The two clocks end within microseconds of each other, so the device sees its own expiry first (status 4) or the CANCEL first (status 1), and Link cannot say which (the same idea as rule 4 of 7.4, for the handler of a call that ended by its deadline). `run_computer_test.sh` therefore accepts either line there, still wants exactly one `ended` line for that call, and keeps the cancel phase strict: status 1 only.

The tests open sockets on 127.0.0.1, hence the tag `local`. `computer_test` also passes with `--config=asan`. With `--//link:streaming=false` Bazel skips `computer_test` and `cross_test`
(the proto has a server stream, and the targets that hold the generated files need streaming), and only the two golden tests run.

### With the Kotlin host

`cross_test` runs `starter_device` and the deploy jar of runtime-kotlin (`.kotlin-jars/host_deploy.jar`, started as `java -jar JAR LOCAL_PORT REMOTE_PORT`).
The jar is no input of Bazel: the test is tagged `external` and `kotlin_host`, is never cached, and takes the jar from `TPP_KOTLIN_HOST_JAR` or from `.kotlin-jars`. A missing jar, or one whose stamp is not the digest of the sources there now (content, not time stamps; the README of `link/tests/interop`), fails the test and prints the command that builds it:

```sh
link/tests/interop/scripts/build_kotlin_jars.sh
bazelisk test //link/examples/starter:cross_test --test_output=all
```

On 2026-12-27 it passed against the jar that was built that day (5 s). Nothing turns that failure into a skip; without the flag `--//tools/external:kotlin_jars=FOLDER` Bazel skips the test (SKIPPED in the summary). The transcript of the host must have `host: session open: names agreed 3, schemas equal true`,
`host: PublishReading: ...`, `host: ConfigureReporting: ...` and `host: ReplayReadings: ... items in order`, and both programs must end well (the device when the script stops it).

## Build for the ESP32-S3

The project is [`esp32s3/`](esp32s3), an ESP-IDF 6 project that uses the Link component of the board (`link/platforms/boards/esp32s3/tpp_link`), the nanopb component of the adapter (`link/adapters/nanopb`, which compiles nanopb's three
files from the folder `TPP_NANOPB_DIR` names) and the sources of this folder: `device.c`, `ramp.c`, `report.c` and the generated service and table files, which `esp32s3/CMakeLists.txt` copies from `golden/starter_device`, and nanopb's `thermo.pb.c` and
`duration.pb.c`, copied from `golden/starter_nanopb`, under their real names into the build
directory. Only `main.c` (and `wifi.c` for Wi-Fi) is written for the board. The transport is a Kconfig choice ("Starter device" in menuconfig), the same sources for both:

| Transport | Configuration | Credentials and addresses |
| --- | --- | --- |
| Bluetooth (NimBLE, peripheral), the default | `sdkconfig.defaults` | `STARTER_NAME`, the name that the device advertises |
| UDP over Wi-Fi (station) | `sdkconfig.defaults;sdkconfig.udp` | `STARTER_WIFI_SSID` and `STARTER_WIFI_PASSWORD` (kept in the `sdkconfig` of your build directory: do not commit it), `STARTER_PEER` (the host, `a.b.c.d:port`) and `STARTER_PORT` (the local port) |

The repository's own build script builds both, offline, with no download (it needs the ESP-IDF, its Python, the Xtensa toolchain and cmake and ninja, named by the environment variables at the top of the script, and the nanopb folder, `TPP_NANOPB_DIR`, or else the line of `user.bazelrc`; a missing folder fails the four starter rows with a message that says so):

```sh
TPP_NANOPB_DIR=/path/to/nanopb bash link/platforms/boards/esp32s3/build.sh OUTPUT_DIRECTORY    # outside the repository; rows starter-bluetooth-c and starter-udp-c, with the others
```

On your own machine, with ESP-IDF set up: `cd link/examples/starter/esp32s3 && idf.py -DTPP_NANOPB_DIR=/path/to/nanopb -D SDKCONFIG_DEFAULTS="sdkconfig.defaults;sdkconfig.udp" set-target esp32s3 build`, and `idf.py menuconfig` for the SSID (`idf.py` itself was not run: the script runs the same CMake files).

Size, built by `build.sh` on 2026-12-27 from runtime-cpp commit f3e7203 with ESP-IDF 6.1.0, `xtensa-esp32s3-elf-gcc` 15.2.0 and nanopb 0.4.9.3 (bytes; the rows of the codec by hand, and what nanopb adds, are under [C or C++](#c-or-c);  "static RAM" is data, bss and the reserved stacks and heap; "of which Link" is the input sections of `libtpp_link*.a`):

| Project | text | data | Static RAM | Of which Link | Image (`elf2image`) |
| --- | --- | --- | --- | --- | --- |
| `starter-bluetooth-c` | 370,799 | 90,956 | 32,652 | 28,422 | 461,872 |
| `starter-udp-c` | 647,232 | 126,324 | 49,360 | 24,668 | 758,368 |

The images were compiled and linked and never flashed: no board was attached. The static RAM includes 8,192 bytes for the link (it needs 2,088 over UDP and 4,696 over Bluetooth, from
`tpp_link_conn_memory_size` and `tpp_link_bluetooth_memory_size`) and 3,432 for the device. The main task has 8 KB of stack.

## Your own service

1. Write the proto and `link.yaml` as in the starter, lint them, and generate the C files for the role of the device and the role of the host (above).
2. Copy the files to `golden/` with the suffix `.golden` (or drop the suffix and the golden test, if you keep generated files as they are). Change `_FILES` and the case names in `BUILD.bazel`.
3. Make the payload header the generated header includes (`acme/thermo/v1/thermo.pb.h` here) with nanopb, from the proto and the options file that `protoc-gen-link` writes with `target=nanopb` (a string, bytes or repeated field needs a bound in
   the proto for it): `docs/nanopb.md` of the link repository has the commands. Copy the files as `golden/starter_nanopb/PATH.golden` and fill the generated codecs struct with `TPP_LINK_NANOPB_DEFINE` and `TPP_LINK_NANOPB_CODEC` (`codecs.h`). The
   generated code only needs the types and the two functions of each message, so a codec by hand (a table of fields, say) works as well, which is how this starter was written before.
4. Rewrite `device.c`: the codecs struct, the handlers of the members your device serves (every handler answers with its `reply`, `send` and `finish` functions and returns OK, or BUSY when it did nothing),
   and the topics it publishes. Keep the order of the setup: the hook, `attach`, `fill`, connect, `use`, `serve`. Keep the loop: step, poll while it did something, tick, step.
5. Free what a served stream holds in its `ended` step, and treat `NOT_FOUND` from `send` or `finish` as the end of the call.
6. Give the hooks of `device_config` in your `main`: the clock, the sensor, what to print.

## Notes on the generated C API

Things that were awkward while writing this, each with the function that causes it:

- Every handler and every callback of the service is given the time: `on_configure`, `on_replay_start`, the steps and the done and item functions of a caller end with `uint64_t now_ms`, the
  time of the call into the runtime that led to it (`tpp_link_now_ms`, ABI 1.2). The device keeps the clock hook `device_config.now_ms` only to sample the temperature and to start its uptime.
- The calls of a host take `deadline_ms` (0 is the default of the method) and give the call id (`uint32_t *call_id`, NULL when not wanted); each method has `thermo_link_cancel_replay_readings(svc, call_id, now_ms)`
  (and `_configure_reporting`), which runs the done function with CANCELLED inside the call. The deadline phase of the host test uses a 1.5 s deadline, not the 10 s of the method.
- The generated header includes `acme/thermo/v1/thermo.pb.h`, which the user must write by hand or generate with nanopb (this starter does: `golden/starter_nanopb`). The generator's output does not name the encode and decode functions; the `*_CODEC` macros take
  them, and the adapter's `TPP_LINK_NANOPB_DEFINE` makes them. A nested message of nanopb has a `has_` flag that the sender must set (see [nanopb](#nanopb)).
- `thermo_link_serve_*` refuses a second serve of one member, so a function that sets up a device twice in one program must start from a zeroed service object.
- A send that says `WOULD_BLOCK` is told when it can send again: the `ready` step of a served stream (and the `ready` callback of a caller's request stream) runs once from `thermo_link_poll`
  after `TPP_LINK_EV_CAN_SEND`, and never when no send was refused. A publish that finds no room has no ready step (a topic has no credit; its room is a queue slot), so `device_turn` still comes back within 20 ms while a reading is unsent.
- `thermo_link_fail_replay_readings` and the other `fail_` functions refuse a status of 0: nothing is sent and the result is `TPP_LINK_E_INVALID_ARGUMENT` (the call stays open, so a handler cannot end a call with OK through `fail_`).
  A handler that passes a status it got from another call (the `failed` step) must not pass 0, so `on_replay_failed` changes it to INTERNAL.
- The generated service files do not test `TPP_LINK_STREAMING`: they are for builds with streaming on, which is why the targets that hold them need the option (`needs_features`). A build with
  `--//link:streaming=false` of a proto that has no stream is not covered by this example.
