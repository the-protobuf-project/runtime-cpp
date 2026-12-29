<!-- SPDX-FileCopyrightText: 2026 The Protobuf Project authors -->
<!-- SPDX-License-Identifier: Apache-2.0 -->
# link

The Link runtime: a C11 core with a C ABI and no heap, a C++20 layer that adds types and no behaviour, the drivers for each wire, and the boards.

<p align="center"><img src="../docs/assets/layers.svg" width="900" alt="Your code calls the C++ or C API, on one C core, over a driver for each wire."></p>

## What is here

| Path | What it holds |
| --- | --- |
| [`include`](include) | The public headers: `tpp/link.h` for C, `tpp/link.hpp` for C++ |
| [`src`](src) | The C core |
| [`hub`](hub) | Several generated services on one link, in C |
| [`drivers`](drivers) | `udp`, `serial`, `memory`, `bluetooth` (peripheral), `mqtt` and `can` |
| [`platforms`](platforms/README.md) | The operating system ports, the stack ports and the boards |
| [`adapters/nanopb`](adapters/nanopb/README.md) | The codecs of nanopb's messages |
| [`examples`](examples) | `thermometer`, `streams`, `starter`, `esp32s3`, `stall` |
| [`tests`](tests), [`benches`](benches), [`fuzz`](fuzz) | Tests, the benchmark program, fuzz checks |

## Build and test

From the root of the repository, with `link` cloned beside it:

```sh
cmake -S . -B build -DTPP_LINK_VECTORS_DIR=../link/vectors
cmake --build build -j 8
ctest --test-dir build -E '^firmware' -j 8
```

With Bazel:

```sh
bazelisk test //link/...
```

## Guides

| Guide | What you do |
| --- | --- |
| [Install and build](../docs/guides/install.md) | Build, test, add to a project |
| [Getting started](../docs/guides/getting-started.md) | Run the lamp device |
| [Transports](../docs/guides/transports.md) | `Connect` and `Use`, and the options |
| [Calls and streams](../docs/guides/calls.md) | Publish, call, stream |
| [Generated services](../docs/guides/services.md) | The typed code, the hub, C |
| [ESP32-S3](../docs/guides/esp32.md) | Put it on a board |

The repository's front page is the [README](../README.md).
