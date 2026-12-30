<!-- SPDX-FileCopyrightText: 2026 The Protobuf Project authors -->
<!-- SPDX-License-Identifier: Apache-2.0 -->
# Baseline of the runtime-cpp run (#33)

The numbers of `pairing` at `6044875`, taken on 2026-12-29 on macOS (Apple clang, arm64) before any change of the run. The summary comment on #33 compares the end of the run with these.

## Tests

| suite | command | passed | skipped | failed |
| --- | --- | ---: | ---: | ---: |
| Bazel, plain | `bazelisk test //...` | 302 | 244 | 0 |
| Bazel, encrypted | `cd link && bazelisk test --@tpp_runtime_cc.link//:security=true //...` | 324 | 222 | 0 |
| CMake | `ctest --test-dir build` (`-DTPP_BUILD_TESTS=ON`, the vectors of `../link/vectors`) | 246 | 0 | 0 |

The 244 skipped tests of the plain suite need a program from outside this repository (`link/bazel/external/README.md`): 209 are in `link/tests/interop` (the Go, Rust and Kotlin peers), the rest in `link/tests/security` (7), `link/tests/trace` (6), `link/examples/starter` (8), `link/drivers/mqtt` (5, a broker), `link/tests/services_cross` (4), `link/tests/vectors` (2), `link/tests/cpp` (2) and `link/tests/calls` (1). `user.bazelrc` gives nanopb, Mbed TLS and OpenSSL, so the tests that need those ran.

At `6044875` the CMake suite had **one failure**, `firmware_headers_test`: the C++26 sweep of `link/bazel/checks/check_headers.sh` called `clang++` itself, without the include roots of link that the firmware headers need (`tpp/link/codes.h`, `tpp/link.hpp`). The first commit of the run fixes it (a member names those roots in `USES_INCLUDES` of its `checks.conf`); the row above is after that fix.

Outside the two build systems, `cargo test` of `firmware/gateway/link-host` (the Rust binding of a host) **fails at `6044875`**: 13 tests (binding 2, calls 5, streams 6). Its mirror of the C ABI is one version behind (`ABI_VERSION` 0x10003 against the header's 0x10004, and `sizeof(struct tpp_link_config)` 160). No workflow runs it.

## Size of the C core (host clang, `tools/size_report.sh link --host`)

clang `-target armv7m-none-eabi -ffreestanding -Os`, counters on. This is not the CI toolchain (the GNU toolchains of the Bazel configs are not in the Bazel cache of this machine, and fetching them is a download), so the budgets of spec.md section 13 are not checked here; the end of the run is measured the same way.

```text
| **total** | **26139** | **0** | **0** |
| frame and packet codec | 3038 | 4096 | 1058 | ok |
```

## Stack (host clang, `tools/stack_report.sh link`)

The deepest public entry point:

```text
| deepest | 496 | receive |
```

## Files

1,739 tracked files, 1,197 of them C or C++ (`.c`, `.h`, `.cc`, `.cpp`, `.hpp`). By member: link 1,204, firmware 264, updates 187, tools 30.
`tools/check_line_limit.sh`: 1,451 files within 200 lines. `tools/check_doc_comments.sh`: 450 headers documented. 0 files with an SPDX line.

The folders with more than 15 tracked files:

| files | folder |
| ---: | --- |
| 78 | `link/src/tpp/link/core` |
| 77 | `firmware/tests` |
| 75 | `link/tests/interop` |
| 48 | `link/tests/vectors` |
| 41 | `link/fuzz` |
| 39 | `firmware/include/tpp/firmware` |
| 38 | `link/tests/cpp` |
| 35 | `link/examples/starter` |
| 35 | `link/drivers/mqtt` |
| 35 | `firmware/src` |
| 32 | `link/drivers/can` |
| 28 | `link/include/tpp/link/cpp` |
| 22 | `link/fuzz/corpus/stream` |
| 21 | `link/drivers/bluetooth/test` |
| 20 | `link/tests/session` |
| 20 | `link/tests/security` |
| 20 | `link/platforms/stacks/mqtt/client` |
| 19 | `tools` |
| 19 | `link/tests/calls` |
| 19 | `link/fuzz/corpus/reassembly` |
| 19 | `link/drivers/conn` |
| 18 | `link/fuzz/corpus/packet` |
| 18 | `link/fuzz/corpus/mqtt` |
| 18 | `docs/assets` |
| 16 | `link/tests/badlink` |
