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
| `tests/` | The fakes (flash, store, slot, boot, clock, hooks), the OpenSSL test provider, the vector runners, the cell tests and the power-cut suite. Not shipped. |
| `BUILD.bazel`, `CMakeLists.txt`, `checks.conf` | The build, and what the checks of `tools/` read. |

## Public headers

| Header | What it declares | Built |
| --- | --- | --- |
| `codes.h` | ABI version, results, the enumerations of the proto (state, reason, decision) | yes |
| `manifest.h` | The 108-byte manifest body, its reading, the version order, the checks of manifest.md section 3 | not yet |
| `journal.h` | The 96-byte record, CRC-32, newer-than and newest of a log | not yet |
| `platform.h`, `crypto.h`, `app.h` | The function tables: boot, slot, store; digest and signature; clock, hooks, the confirm settings | not yet |
| `core.h` | The device core: memory size, init, start, poll, and the calls of the service | not yet |

## Status by work package (docs/updates/plan.md section 2)

| WP | What | Status |
| --- | --- | --- |
| 1 | The map (this file) | done |
| 2 | The manifest codec and the runner of manifest.vec | not yet |
| 3 | The journal record, the fake flash and store, the cell tests, the runner of journal.vec | not yet |
| 4 | The fake slot, boot, clock, hooks; the OpenSSL test provider | not yet |
| 5 | The device core, the power-cut suite, size and stack | not yet |
| 6 to 10 | The C host, the C++ face, Kotlin interop, the adaptors, Go and Rust | not started |
