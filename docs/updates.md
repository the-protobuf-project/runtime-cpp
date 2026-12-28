# updates: the map

The member `updates` (folder `updates/`, issue runtime-cpp#17) is the device side of firmware updates above Link, written in C. This file says what is built, how it is
tested and against what. The design is the folder docs/updates/ of the link repository (README.md there lists sixteen documents); the plan with the acceptance of each work
package is its plan.md section 2. The folder map and the public headers are in [updates/README.md](../updates/README.md).

## Rules of the member

- It is a member like `link`: a line in `tools/members.txt`, a `checks.conf`, Bazel packages (`//updates/...`), a CMake list for the library, the same scripts of `tools/`.
- It depends on `link` and never the reverse. Its public headers stand alone (`tools/check_headers.sh updates`): they repeat the numbers of Link's codes, and a test compares them.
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
| power-cut suite | the device core over the fakes, a cut at every durable operation | tests.md sections 2 and 3 |
| provider checks | RFC 8032 and FIPS 180 vectors through the crypto table | published values in the test |

The vector files are read from the link repository through the module `tpp_link` (the override in `user.bazelrc`, or the pinned commit of `MODULE.bazel`): the link repository exports
no label for them, so `tests/vectors.bzl` makes `@updates_vectors` with a symlink to each file; a module without the files makes those tests say SKIPPED. The pinned commit of `MODULE.bazel` is
older than the folder `updates/vectors`, so a build without the override says SKIPPED until the pin is moved.

## Status

See the table of work packages in [updates/README.md](../updates/README.md); each commit of the member says which acceptance line of plan.md section 2 it meets.
