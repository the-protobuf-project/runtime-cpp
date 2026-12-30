<!-- SPDX-FileCopyrightText: 2026 The Protobuf Project authors -->
<!-- SPDX-License-Identifier: Apache-2.0 -->
# Install and build

Homebrew first. Until the first release, build from a checkout. Nothing of runtime-cpp is published to a registry, and the version in its files is `0.0.0`.

## Homebrew

```sh
brew install protobuf
brew install --cask the-protobuf-project/tap/protoc-gen-link
```

> [!NOTE]
> Not tried: the cask does not exist yet. It comes with the first release. Use [build the plugin from source](https://github.com/the-protobuf-project/link/blob/main/docs/guides/install.md#build-from-source) until then.

## Tools

| Tool | For | Version |
| --- | --- | --- |
| A C11 and C++20 compiler | everything | Apple clang 21.0.0 |
| CMake | the CMake build | 3.20 or newer; 4.5.2 was used |
| `protoc`, Rust with `cargo` | `protoc-gen-link` from source | protoc 37.0 |
| nanopb and Python 3 with `protobuf` | the messages of a generated service | nanopb 0.4.9.3 (zlib licence), never vendored, never downloaded |
| Bazelisk | the Bazel build | `.bazelversion` pins Bazel 9.4.0 |
| An MQTT 5 broker | the MQTT wire only | a test broker is in runtime-go |
| Mbed TLS 3.6, OpenSSL 3 | the tests of encryption and updates only | |
| ESP-IDF | the ESP32-S3 | 6.1.0 |

```sh
xcode-select --install
brew install cmake protobuf rust
```

```sh
sudo apt install build-essential cmake git protobuf-compiler cargo
```

> [!NOTE]
> Not tried: these two install lines, and Linux. The tools were there already.

nanopb's generator needs the Python package `protobuf` of the same version as `protoc` (`python3 -m pip install protobuf`). Not tried: that line. A package that is older than `protoc` stops the generator: see [Troubleshooting](troubleshooting.md).

## Get the code

Clone the three repositories side by side. The tests read the test vectors from `../link`, and a generated service needs nanopb beside your project.

```sh
git clone https://github.com/the-protobuf-project/runtime-cpp.git
git clone https://github.com/the-protobuf-project/link.git
git clone --branch 0.4.9.3 https://github.com/nanopb/nanopb.git
```

> [!NOTE]
> Not tried: `git clone` from GitHub, here. The runs in these guides used a copy made with `git archive`.

## Build and test

```sh
cd runtime-cpp
cmake -S . -B build -DTPP_LINK_VECTORS_DIR=../link/vectors
cmake --build build -j 8
ctest --test-dir build -E '^firmware' -j 8
```

CMake finds the compiler by itself and prints, among other lines:

```text
-- tests: googletest not found, using tests/minigtest
-- nanopb adapter: SKIPPED, no nanopb folder was given. It needs nanopb (zlib licence, https://github.com/nanopb/nanopb, 0.4.9.3 tested) and never downloads it: -DTPP_NANOPB_DIR=/path/to/nanopb
```

The build took 21 seconds with 8 jobs. `ctest` ended with:

```text
100% tests passed out of 183
```

> [!NOTE]
> `-E '^firmware'` leaves out the tests of [`firmware`](../../firmware/README.md), a folder that is still changing. A full `ctest` ran 200 tests, and `firmware_headers_test` failed.

Add `-DTPP_NANOPB_DIR=../nanopb` to build the nanopb adapter.

## Run an example

A CMake build makes the examples. The thermometer is a device and an app in one program, over UDP on this computer:

```sh
./build/link/examples/thermometer
```

```text
app:    21.50 C
device: interval is now 500 ms
done:   the call was answered and the reading acknowledged
```

Over UDP the first two lines can come in either order. `thermometer memory` uses a wire in memory, with no socket, and always prints the app line first. The `streams_sum`, `streams_count` and `streams_double` examples print `sum of 1..100: 5050`, `received 50 numbers, 50 in order` and `received 40 doubled numbers, 40 in order`.

## Build with Bazel

Point Bazel at the `link` checkout beside this one (the script writes it into the `user.bazelrc` of each member that uses it), then run one test:

<!-- clean-clone:setup -->
```sh
tools/link_checkout.sh ../link
```
<!-- /clean-clone:setup -->

<!-- clean-clone:check -->
```sh
cd link && bazelisk test //tests/vectors:vec_frame
```
<!-- /clean-clone:check -->

CI runs these two blocks in a new clone, on macOS and Linux, with Bazel 8.9.0 and 9.4.0.

Each member is a Bazel module of its own (`tpp_runtime_cc.link`, `.updates`, `.firmware`): Bazel runs in its folder, and the labels are its own.
The `user.bazelrc` of the root applies in every member.

```sh
cd link
bazelisk test //...                                               # the tests, with the shared test vectors
bazelisk test //... --@tpp_runtime_cc.link//:streaming=false      # without streaming calls
bazelisk test --config=asan //...                                 # with AddressSanitizer
bazelisk run //examples:thermometer                               # the example above
cd ..
tools/each_member.sh bazelisk test //...                          # every member
tools/check_both.sh                                               # the plain and the protected suite, one PASS or FAIL line each
```

> [!NOTE]
> Not tried from a new clone: the other Bazel commands of this section.

`user.bazelrc` is git-ignored. It also holds `common --repo_env=TPP_NANOPB_DIR=...`, `TPP_MBEDTLS_DIR` and `TPP_OPENSSL_DIR`. A test that needs a folder you did not give is skipped, and the Bazel summary says `SKIPPED`.

## Work on the code

```sh
tools/check_clean_clone.sh                          # clones this repository and link into a temporary folder, runs the set-up lines, removes everything
node docs/assets/kit/render.ts docs/assets --check  # the diagrams match their sources
```

> [!NOTE]
> Not tried: those two commands.

## Use it in your project

Take the code from a checkout.

### CMake

```cmake
set(TPP_BUILD_TESTS OFF CACHE BOOL "")
add_subdirectory(../runtime-cpp/link runtime-cpp-link)
target_include_directories(device PRIVATE ../runtime-cpp)
target_link_libraries(device PRIVATE tpp::link tpp::link_cpp tpp::link_udp tpp_link_os)
```

`EXCLUDE_FROM_ALL` on `add_subdirectory` builds only what you link. With `TPP_BUILD_TESTS` off the tests are left out.

### Bazel

Each member is a module: add the ones you use. In `MODULE.bazel`, with the commit you want (or `local_path_override(module_name = "tpp_runtime_cc.link", path = "../runtime-cpp/link")`):

```starlark
bazel_dep(name = "tpp_runtime_cc.link", version = "0.0.0")
git_override(
    module_name = "tpp_runtime_cc.link",
    commit = "<commit>",
    remote = "https://github.com/the-protobuf-project/runtime-cpp.git",
    strip_prefix = "link",
)
```

Depend on `@tpp_runtime_cc.link//:link`, `@tpp_runtime_cc.link//:cpp` and a driver: `@tpp_runtime_cc.link//drivers/udp:cpp` for the C++ factories,
`@tpp_runtime_cc.link//drivers/udp` for the C ones. `tpp_runtime_cc.updates` and `tpp_runtime_cc.firmware` are added the same way (`strip_prefix`
`updates` or `firmware`); each brings link with it.

> [!NOTE]
> Not tried: Bazel.

The Bazel and CMake name of every library is in [link's README](../../link/README.md#targets).

### Boards

ESP-IDF has a component, `link/platforms/boards/esp32s3/tpp_link`: see [ESP32-S3](esp32.md). PlatformIO has a manifest, `link/library.json`, for the ESP32-S3 only. The Pico SDK and Zephyr have files of their own: [how an application picks its board](../../link/platforms/README.md#how-an-application-picks-its-board). The core is plain C11 with no operating system calls. The clock and the signal are in the platform layer.

> [!NOTE]
> Not tried: PlatformIO, the Pico SDK and Zephyr builds, here. Arduino on ESP32 is not built.

## Next

[Getting started](getting-started.md) builds a lamp device and runs it.
