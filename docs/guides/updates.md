<!-- SPDX-FileCopyrightText: 2026 The Protobuf Project authors -->
<!-- SPDX-License-Identifier: Apache-2.0 -->
# Firmware updates, the device side

The folder [`updates`](../../updates/README.md) is the device side of firmware updates above Link, in C. A signed release is offered, downloaded into the slot that is not running, checked, tried once, and kept only when it is confirmed. The general guide is [link's Firmware updates](https://github.com/the-protobuf-project/link/blob/main/docs/guides/updates.md).

It writes no cryptography. SHA-256 and the signature check come through a table you supply, and no key of a product is here.

> [!WARNING]
> Nothing has run on a board. The platform of the example is a fake flash and a fake bootloader.

## Build

```sh
cmake -S . -B build -DTPP_UPDATES_SERVICE=ON -DTPP_NANOPB_DIR=/path/to/nanopb
cmake --build build --target tpp_updates tpp_updates_service tpp_updates_host      # run: they build
```

The device links `tpp::updates` (the C core), `tpp::updates_service` (serves the generated update service on a Link) and the host `tpp::updates_host`. They build. The tests are Bazel's for now (`cd updates && bazelisk test //...`). They need OpenSSL 3 in `TPP_OPENSSL_DIR`.

> [!NOTE]
> Not tried: the Bazel tests.

## Run a device and a host

A device and a host over UDP on 127.0.0.1, with a fake flash and bootloader. These are the programs of [`two_process_test.sh`](../../updates/examples/two_process_test.sh). Build them with `cd updates && bazelisk build //examples:all`.

```

The host exited with 0 (confirmed). Its last lines, and the device's, with the lines that hold a path left out:
```

The host exited with 0 (confirmed). Its last lines, and the device's:

```text
host: record attempt 1 state 6 reason 0 offset 40000 of 40000 segments 1 sent 40000 resent 0 calls 7 errors 0 outcome 0
host: record attempt 1 state 7 reason 0 offset 40000 of 40000 segments 1 sent 40000 resent 0 calls 10 errors 1 outcome 0
host: record attempt 1 state 8 reason 0 offset 40000 of 40000 segments 1 sent 40000 resent 0 calls 12 errors 1 outcome 0
host: outcome 1 reason 0 segments 1 sent 40000 resent 0 calls 12 errors 1
device: running 1.0.0.1 confirmed, state 1 attempt 0
device: listening
device: record attempt 1 state 3 offset 4096 of 40000
device: record attempt 1 state 6 offset 40000 of 40000
device: restart requested, state saved
device: running 1.0.0.2 in trial, state 7 attempt 1
device: record attempt 1 state 8 offset 40000 of 40000
```

> [!NOTE]
> Not tried: building these three programs, here. The run used binaries that another session had built.

> [!CAUTION]
> The signing key of the example is public. It is in RFC 8032 and in this repository, for tests only. Anybody can sign for the fake device. The CRC of the journal finds torn writes and is no protection against an attacker. The ESP-IDF and Zephyr adaptors are source only, syntax-checked and never linked or run ([`adaptors/README.md`](../../updates/adaptors/README.md)).
