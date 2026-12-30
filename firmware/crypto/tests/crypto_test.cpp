// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/crypto/tests/crypto_test.cpp crypto_test.cpp: the crypto interface of
 * the library (crypto/src/psa.c, the file that the ESP32-S3 uses too) on a computer, over
 * Mbed TLS 4: against the published vectors (RFC 7748, RFC 8439, RFC 4231, RFC 5869, FIPS
 * 180), in place as Link uses it, and what it takes from the heap. It shows that psa.c
 * calls the library rightly; the library as ESP-IDF builds it for the chip, with the
 * chip's SHA engine, is not tested here. @ingroup fw_crypto */
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <utility>

#include "gtest/gtest.h"
#include "link/tests/security/hex.h"
#include "mbedtls/platform.h"
#include "tpp/firmware/crypto/crypto.h"

namespace {
using tpp_sec::hex;
using tpp_sec::str;
using Bytes = std::vector<std::uint8_t>;

/// The crypto provider of the firmware, under test.
const tpp_link_crypto& C() {
  return *tpp_fw_crypto();
}
/// The size of b as the provider takes it.
std::uint32_t Len(const Bytes& b) {
  return static_cast<std::uint32_t>(b.size());
}
/// The bytes of s.
Bytes Text(const std::string& s) {
  return {s.begin(), s.end()};
}

std::string Sha(const Bytes& a, const Bytes& b = {}) {
  std::uint8_t out[32];
  return C().hash(nullptr, a.data(), Len(a), b.data(), Len(b), out) == TPP_LINK_CRYPTO_OK
             ? str(out, 32)
             : "failed";
}
std::string Mac(const Bytes& key, const Bytes& a, const Bytes& b = {}) {
  std::uint8_t out[32];
  return C().hmac(nullptr, key.data(), Len(key), a.data(), Len(a), b.data(), Len(b),
                  out) == TPP_LINK_CRYPTO_OK
             ? str(out, 32)
             : "failed";
}
/// X25519 of a scalar and a point, both in hex: the shared secret in hex, or "failed".
std::string Dh(const std::string& scalar, const std::string& point) {
  std::uint8_t out[32];
  return C().dh(nullptr, hex(scalar).data(), hex(point).data(), out) == TPP_LINK_CRYPTO_OK
             ? str(out, 32)
             : "failed";
}

TEST(Crypto, Sha256OfOneAndOfTwoParts) {
  EXPECT_EQ(Sha({}), "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
  EXPECT_EQ(Sha(Text("abc")),
            "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
  EXPECT_EQ(Sha(Text("a"), Text("bc")), Sha(Text("abc")));
}

TEST(Crypto, X25519OfRfc7748) {
  EXPECT_EQ(Dh("a546e36bf0527c9d3b16154b82465edd62144c0ac1fc5a18506a2244ba449ac4",
               "e6db6867583030db3594c1a424b15f7c726624ec26b3353b10a903a6d0ab1c4c"),
            "c3da55379de9c6908e94ea4df28d084f32eccf03491c71f754b4075577a28552");
  EXPECT_EQ(Dh("4b66e9d4d1b4673c5ad22691957d6af5c11b6421e0ea01d42ca4169e7918ba0d",
               "e5210f12786811d3f4b7959d0538ae2c31dbe7106fc03c3efc4cd549c715a493"),
            "95cbde9476e8907d7aade45cb4b873f88b595a68799fa152e6f8f7647aac7957");
}

TEST(Crypto, AValueOfLowOrderIsRejected) {
  const Bytes scalar(32, 0x77), zero(32, 0);
  std::uint8_t out[32];
  EXPECT_EQ(C().dh(nullptr, scalar.data(), zero.data(), out), TPP_LINK_CRYPTO_E_REJECTED);
}

TEST(Crypto, AKeyPairIsFreshAndItsHalvesFit) {
  std::uint8_t p1[32], q1[32], p2[32], q2[32], again[32], nine[32] = {9};
  ASSERT_EQ(C().keypair(nullptr, p1, q1), TPP_LINK_CRYPTO_OK);
  ASSERT_EQ(C().keypair(nullptr, p2, q2), TPP_LINK_CRYPTO_OK);
  EXPECT_NE(std::memcmp(p1, p2, 32), 0);
  ASSERT_EQ(C().dh(nullptr, p1, nine, again), TPP_LINK_CRYPTO_OK);
  EXPECT_EQ(std::memcmp(q1, again, 32), 0);
}

TEST(Crypto, HmacOfRfc4231AndTheEmptyKeyOfRfc5869) {
  EXPECT_EQ(Mac(Bytes(20, 0x0b), Text("Hi There")),
            "b0344c61d8db38535ca8afceaf0bf12b881dc200c9833da726e9376c2e32cff7");
  EXPECT_EQ(Mac(Text("Jefe"), Text("what do ya "), Text("want for nothing?")),
            "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843");
  EXPECT_EQ(Mac(Bytes(131, 0xaa),
                Text("Test Using Larger Than Block-Size Key - Hash Key First")),
            "60e431591ee0b67f0d8a26aacbf5b77f8e0bc6213728c5140546040f0ee37f54");
  EXPECT_EQ(Mac({}, Bytes(22, 0x0b)),
            "19ef24a32c717b167f33a91d6f648bdf96596776afdb6377ac434c1c293ccb04");
}

TEST(Crypto, HashAndHmacMayWriteOverAnyInput) {
  const Bytes a0(32, 7), b0(32, 9), k0(32, 3);
  Bytes a = a0, b = b0, k = k0;
  ASSERT_EQ(C().hash(nullptr, a.data(), 32, b0.data(), 32, a.data()), TPP_LINK_CRYPTO_OK);
  EXPECT_EQ(str(a), Sha(a0, b0));
  a = a0;
  for (Bytes* out : {&k, &a, &b}) {
    ASSERT_EQ(C().hmac(nullptr, k.data(), 32, a.data(), 32, b.data(), 32, out->data()),
              TPP_LINK_CRYPTO_OK);
    EXPECT_EQ(str(*out), Mac(k0, a0, b0));
    k = k0, a = a0, b = b0;
  }
}

const char kText[] =
    "Ladies and Gentlemen of the class of '99: If I could offer you only one tip for the "
    "future, sunscreen would be it.";
const char kSealed[] =
    "d31a8d34648e60db7b86afbc53ef7ec2a4aded51296e08fea9e2b5a736ee62d63dbea45e8ca9671282fa"
    "fb69da92728b1a71de0a9e060b2905d6a5b67ecd3b3692ddbd7f2d778b8c9803aee328"
    "091b58"
    "fab324e4fad675945585808b4831d7bc3ff4def08e4b7a9de576d26586cec64b61161ae10b594f09e26a"
    "7e902ecbd0600691";

TEST(Crypto, ChaCha20Poly1305OfRfc8439InPlaceAndEveryChangeIsRefused) {
  const Bytes key =
                  hex("808182838485868788898a8b8c8d8e8f909192939495969798999a9b9c9d9e9f"),
              nonce = hex("070000004041424344454647"),
              ad = hex("50515253c0c1c2c3c4c5c6c7");
  Bytes box = Text(kText);
  const std::uint32_t n = Len(box);
  box.resize(n + 16);
  ASSERT_EQ(C().seal(nullptr, key.data(), nonce.data(), ad.data(), 12, box.data(), n,
                     box.data()),
            TPP_LINK_CRYPTO_OK);
  EXPECT_EQ(str(box), kSealed);
  const auto open = [n](Bytes b, const Bytes& k, const Bytes& no, const Bytes& a) {
    return C().open(nullptr, k.data(), no.data(), a.data(), Len(a), b.data(), n,
                    b.data());
  };
  EXPECT_EQ(open(box, key, nonce, ad), TPP_LINK_CRYPTO_OK);
  const auto flip = [](Bytes b, std::size_t i) {
    b[i] ^= 1;
    return b;
  };
  EXPECT_EQ(open(flip(box, 0), key, nonce, ad), TPP_LINK_CRYPTO_E_AUTH);
  EXPECT_EQ(open(flip(box, n + 15), key, nonce, ad), TPP_LINK_CRYPTO_E_AUTH);
  EXPECT_EQ(open(box, flip(key, 31), nonce, ad), TPP_LINK_CRYPTO_E_AUTH);
  EXPECT_EQ(open(box, key, flip(nonce, 11), ad), TPP_LINK_CRYPTO_E_AUTH);
  EXPECT_EQ(open(box, key, nonce, flip(ad, 0)), TPP_LINK_CRYPTO_E_AUTH);
  ASSERT_EQ(C().open(nullptr, key.data(), nonce.data(), ad.data(), 12, box.data(), n,
                     box.data()),
            TPP_LINK_CRYPTO_OK);
  EXPECT_EQ(std::memcmp(box.data(), kText, n), 0);
}

// The heap of the library, counted: the block sizes are in front of the blocks.
std::size_t g_live = 0, g_peak = 0;
int g_left = -1;  // how many blocks may still be given; -1: any number
constexpr std::size_t kHead = 16;
/// calloc for the crypto library, counted: refuses once g_left blocks were given, and
/// keeps the live and the peak bytes.
void* Take(std::size_t n, std::size_t size) {
  if (g_left == 0) {
    return nullptr;
  }
  if (g_left > 0) {
    --g_left;
  }
  auto* p = static_cast<std::uint8_t*>(std::calloc(1, n * size + kHead));
  if (p == nullptr) {
    return nullptr;
  }
  const std::size_t all = n * size;
  std::memcpy(p, &all, sizeof all);
  g_live += all;
  g_peak = std::max(g_peak, g_live);
  return p + kHead;
}
/// free for the crypto library, counted.
void Give(void* q) {
  if (q == nullptr) {
    return;
  }
  auto* p = static_cast<std::uint8_t*>(q) - kHead;
  std::size_t all = 0;
  std::memcpy(&all, p, sizeof all);
  g_live -= all;
  std::free(p);
}

TEST(Crypto, EveryBlockIsGivenBackAndAnEmptyHeapIsARefusal) {
  Bytes k(32, 5), box(64, 1), pub(32, 9);
  std::uint8_t out[32];
  const std::pair<const char*, std::function<std::int32_t()>> calls[] = {
      {"hash", [&] { return C().hash(nullptr, k.data(), 32, k.data(), 32, out); }},
      {"hmac",
       [&] { return C().hmac(nullptr, k.data(), 32, k.data(), 32, nullptr, 0, out); }},
      {"seal",
       [&] {
         return C().seal(nullptr, k.data(), k.data(), nullptr, 0, box.data(), 48,
                         box.data());
       }},
      {"keypair", [&] { return C().keypair(nullptr, out, pub.data()); }},
      {"dh", [&] { return C().dh(nullptr, k.data(), pub.data(), out); }},
  };
  ASSERT_EQ(mbedtls_platform_set_calloc_free(&Take, &Give), 0);
  for (const auto& [name, call] : calls) {
    g_peak = g_live = 0;
    EXPECT_EQ(call(), TPP_LINK_CRYPTO_OK) << name;
    EXPECT_EQ(g_live, 0u) << name;
    std::printf("heap of %s: at most %zu bytes at once, on this computer\n", name,
                g_peak);
    if (g_peak == 0) {
      continue;
    }
    int blocks = 0;  // refuse the first block, then a later one (each of the first 16),
                     // until the call needs no more
    for (std::int32_t rc = TPP_LINK_CRYPTO_E_FAIL;
         rc != TPP_LINK_CRYPTO_OK && blocks < 100000; blocks += 1 + blocks / 16) {
      g_left = blocks;
      rc = call();
      EXPECT_TRUE(rc == TPP_LINK_CRYPTO_OK || rc == TPP_LINK_CRYPTO_E_FAIL)
          << name << " block " << blocks << ": " << rc;
      EXPECT_EQ(g_live, 0u) << name << " block " << blocks;
      g_left = -1;
    }
    EXPECT_LT(blocks, 100000) << name;
  }
  ASSERT_EQ(mbedtls_platform_set_calloc_free(&std::calloc, &std::free), 0);
}

}  // namespace
