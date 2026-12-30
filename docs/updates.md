<!-- SPDX-FileCopyrightText: 2026 The Protobuf Project authors -->
<!-- SPDX-License-Identifier: Apache-2.0 -->
# updates: the map

The member `updates` (folder `updates/`, issue runtime-cpp#17) is the device side of firmware updates above Link, written in C. This file says what is built, how it is
tested and against what. The design is the folder docs/updates/ of the link repository (README.md there lists the documents); the folder map and the public headers are in [updates/README.md](../updates/README.md).

## Rules of the member

- It is a member like `link`: a line in `tools/members.txt`, a `checks.conf`, Bazel packages (`@tpp_runtime_cc.updates//...`), a CMake list for the library, the same scripts of `tools/`.
- It depends on `link` and never the reverse. Its public headers stand alone (`link/bazel/checks/check_headers.sh updates`): they repeat the numbers of Link's codes, and a test compares them.
- No allocation, no globals; the caller gives the memory. A doc comment on every public name; no hand-written file above 200 lines.
- No cryptography of its own: SHA-256 and the signature check are the function table `tpp_updates_crypto_ops`. The product's key is the application's; no key of a product is here.
- Ed25519 is the test algorithm, and the key is RFC 8032 section 7.1 TEST 1, which the vector files carry. The CRC-32 of the journal finds accidents and is never protection against an attacker.

## The test provider: OpenSSL 3, outside the repository

The tests that verify a signature or hash an image use libcrypto of OpenSSL 3 (SHA-256 and Ed25519). It is not vendored and never downloaded: the folder is named by the repo
environment variable `TPP_OPENSSL_DIR` (for example `common --repo_env=TPP_OPENSSL_DIR=/opt/homebrew/opt/openssl@3` in the git-ignored `user.bazelrc`), as Link's tests find Mbed TLS
with `TPP_MBEDTLS_DIR`. Without the variable the tests that need it are replaced by one that says SKIPPED. It is a provider for tests; a device links its own library.

## What is tested against what

| Test | Against | Where the expected values come from |
| --- | --- | --- |
| manifest runner | `updates/vectors/manifest.vec` of the link repository (314 cases) | the file; never recomputed |
| journal runner | `journal.vec` (271 cases) | the file |
| cell tests | the fake flash and store | docs/updates/tests.md section 7 |
| power-cut suite | the device core over the fakes, a cut at every durable operation; every run has a bound on steps and on restarts (a device that restarts for ever fails it) | tests.md sections 2 and 3 |
| provider checks | RFC 8032 and FIPS 180 vectors through the crypto table | published values in the test |
| service glue (`service_test`) | the generated device service over the core, through a memory pair with a seeded bad link | the calls of docs/updates/service.md |
| host (`host_test`) | the C host against the device over the rig (loss, blackout, restart, cut session, slow core); every run ends with host and device in agreement | tests.md section 4 |
| two processes (`examples/two_process_test.sh`) | a device program and a host program over UDP on 127.0.0.1: a host killed in the upload, a resume, a trial boot, a confirm, a revert, then the device itself killed with SIGKILL (in an upload, and after ApplyUpdate) and started again | the public test key only |
| C++ face (`face_test`) | scenarios 1, 6, 9 and 11 through `tpp::updates::Updates` and through the C updater, with a recorder of the calls to the platform | the same sequence of calls |
| key check (`adaptors/check_keys_test`) | a table with a test key id (4294967280 and up) fails | the script's own cases |

The adaptors for ESP-IDF and Zephyr (`updates/adaptors`) are source only: they were syntax-checked, never linked or run, and the README there says what each call is and what is not known.

The vector files are read from the link repository through the module `tpp_link` (the override in `user.bazelrc`, or the pinned commit of `MODULE.bazel`): the link repository exports
no label for them, so `tests/vectors.bzl` makes `@updates_vectors` with a symlink to each file; a module without the files makes those tests say SKIPPED. The pinned commit of `MODULE.bazel` is
older than the folder `updates/vectors`, so a build without the override says SKIPPED until the pin is moved.

## Size and stack

`tools/size_report.sh updates cortex_m4` (the CI toolchain, GCC 13.2.1) gives 7,089 bytes of text for the whole core on cortex_m4 (the read-back of ApplyUpdate in the polls added 68); `tools/stack_report.sh --cross cortex_m4 updates` gives
820 bytes for the deepest entry point (`tpp_updates_offer`), callbacks of the platform excluded. The service glue (`@tpp_runtime_cc.updates//service`) is 5,046 bytes of text on cortex_m4 and its deepest entry point is 240 bytes;
the host (`@tpp_runtime_cc.updates//host`) is 5,626 bytes and its procedure `tpp_updates_host_run` is 1,584 bytes of stack (the calls alone, 296 at most). These last figures leave out nanopb, Link and the generated service
(their own size), and the stack figures leave out what the glue calls in other libraries. The budgets are in `updates/checks.conf` (8,192 and 10,240 bytes of text; 1,024 bytes of stack).

## Status

The device core, the host in C and the C++ face are built and tested, on a computer only. The adaptors are source only: see [updates/adaptors/README.md](../updates/adaptors/README.md).
