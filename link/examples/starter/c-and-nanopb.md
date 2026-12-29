<!-- SPDX-FileCopyrightText: 2026 The Protobuf Project authors -->
<!-- SPDX-License-Identifier: Apache-2.0 -->
# The starter: C or C++, and nanopb

Two choices of [the starter](README.md): the C device or the C++ one, and the nanopb that both use for their messages.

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
  The stack that `pb_encode` and `pb_decode` use was not measured. The Wi-Fi and Bluetooth stacks are most of every image. The size table under [Build for the ESP32-S3](README.md#build-for-the-esp32-s3) has the C rows of the same run.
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
