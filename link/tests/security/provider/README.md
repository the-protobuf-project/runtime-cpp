<!-- SPDX-FileCopyrightText: 2026 The Protobuf Project authors -->
<!-- SPDX-License-Identifier: Apache-2.0 -->
# Host test provider of the crypto interface

Test only. It implements `tpp_link_crypto` (link/include/tpp/link/security.h) on a computer, so that Link's security can be tested; a device links its own PSA Crypto or Mbed TLS through its own struct.

- Library: Mbed TLS 3.6 (Apache-2.0, https://github.com/Mbed-TLS/mbedtls; 3.6.5 tested). It is **not vendored and never downloaded**: set the folder of a checkout in user.bazelrc, for example
  `common --repo_env=TPP_MBEDTLS_DIR=/path/to/mbedtls`. Without the variable the tests of link/tests/security are replaced by one test that prints a message and passes.
- Files compiled (config: tpp_mbedtls_config.h): library/md.c, sha256.c, chachapoly.c, chacha20.c, poly1305.c, platform_util.c, constant_time.c and 3rdparty/everest/library/Hacl_Curve25519_joined.c.
- SHA-256, HMAC-SHA-256 and ChaCha20-Poly1305 are the library's; X25519 is the Everest scalar multiplication of the library; private keys come from /dev/urandom;
  the constant-time compare is a plain accumulate loop (the library's is not exported by this configuration). None of this is for a product.
- Checked against RFC 7748, RFC 8439, FIPS 180, RFC 4231 and RFC 5869 by link/tests/security/primitives_test.cc.
