<!-- SPDX-FileCopyrightText: 2026 The Protobuf Project authors -->
<!-- SPDX-License-Identifier: Apache-2.0 -->
# Encryption in C++

Link's own protection is off by default. It is a Noise handshake with a pre-shared key and a SEALED packet ([spec.md](https://github.com/the-protobuf-project/link/blob/main/docs/spec.md), sections 3.7 and 10). A protected link never falls back to a plain session. The general guide is [link's Encryption](https://github.com/the-protobuf-project/link/blob/main/docs/guides/encryption.md).

> [!CAUTION]
> This design has had no independent security review. Nothing here says it is secure. It needs a review before a product relies on it.

The core has no cryptography of its own. X25519, ChaCha20-Poly1305, SHA-256 and HMAC-SHA-256 come from your library, through the `tpp_link_crypto` table of [`security.h`](../../link/include/tpp/link/security.h).

## Turn it on

1. Build with it: `-DTPP_LINK_SECURITY=ON` (Bazel: `--@tpp_runtime_cc.link//:security=true`).
2. Give the limits `.secure = true`, and the config a `Security`: the crypto table, a function that gives the 32-byte key of a `key_id` (it never stores or logs it), and your own `key_id`.

```cpp
constexpr Limits kSecure{.max_packet = 244, .mtu = 244, .max_message = 64, .secure = true};

Config c{.names = link_table::kNames, .schema_digest = link_table::kSchemaDigest, .codecs = {Codec::Protobuf}};  // the numbers of the generator
c.security = {.crypto = &kCrypto, .key_for = &KeyFor, .user = nullptr, .key_id = 1};
```

Both ends must be protected. A protected side never opens against an unprotected peer, and says `Ev::SecurityDiffers` (a hint) or `Ev::SecurityRefused` with the reason in `Event::refusal()`.

## What a refusal looks like

The crypto table of this test program only fails, to show the refusal. A real one is yours. A `Config` with security and `Limits` without `secure` is not initialised (`InvalidArgument`), and two protected links over a failing library never open.

```text
security in the Config, Limits not secure: InvalidArgument
both ends with a failing crypto library: A is not open
```

## Test it

`tools/check_both.sh` runs the plain and the protected suite with Bazel. The protected tests need an Mbed TLS 3.6 folder in `TPP_MBEDTLS_DIR`. It is not vendored, and without it the tests are skipped with a message. What it costs is in [What it costs](costs.md).

> [!NOTE]
> Not tried: the Bazel protected suite, here. The CMake tests do not run the protected suite.
