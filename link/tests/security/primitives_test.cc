// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/security/primitives_test.cc The primitives of the crypto interface
 * (tpp/link/security.h) against the published vectors, through the function pointers and
 * nothing else: the provider is the host provider over Mbed TLS 3.6
 * (provider/provider.h). RFC 7748 section 5.2 and 6.1, RFC 8439 section 2.8.2, FIPS 180
 * (the SHA-256 examples of the library's suites), RFC 4231 test cases 1, 2, 3 and 6, RFC
 * 5869 test case 3 (the HKDF of Noise has no info). @ingroup link_tests */
#include <cstring>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "hex.h"
#include "provider.h"
#include "tpp/link/security.h"

using tpp_sec::hex;
using tpp_sec::str;

namespace {

/// The crypto provider of the tests.
const tpp_link_crypto* C() {
  return tpp_test_crypto();
}

/// SHA-256 of a then b, in hex.
std::string sha(const std::string& a, const std::string& b = "") {
  uint8_t out[32];
  EXPECT_EQ(C()->hash(C()->user, reinterpret_cast<const uint8_t*>(a.data()),
                      static_cast<uint32_t>(a.size()),
                      reinterpret_cast<const uint8_t*>(b.data()),
                      static_cast<uint32_t>(b.size()), out),
            TPP_LINK_CRYPTO_OK);
  return str(out, 32);
}

std::string mac(const std::vector<uint8_t>& key, const std::vector<uint8_t>& a,
                const std::vector<uint8_t>& b = {}) {
  uint8_t out[32];
  EXPECT_EQ(C()->hmac(C()->user, key.data(), static_cast<uint32_t>(key.size()), a.data(),
                      static_cast<uint32_t>(a.size()), b.data(),
                      static_cast<uint32_t>(b.size()), out),
            TPP_LINK_CRYPTO_OK);
  return str(out, 32);
}

/// X25519 of a scalar and a point, both in hex: the result in hex.
std::string x25519(const std::string& scalar, const std::string& point) {
  uint8_t out[32];
  auto s = hex(scalar), p = hex(point);
  EXPECT_EQ(C()->dh(C()->user, s.data(), p.data(), out), TPP_LINK_CRYPTO_OK);
  return str(out, 32);
}

/// The bytes of s.
std::vector<uint8_t> bytes(const std::string& s) {
  return std::vector<uint8_t>(s.begin(), s.end());
}

TEST(Primitives, Sha256AndTheTwoPartInput) {
  EXPECT_EQ(sha(""), "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
  EXPECT_EQ(sha("abc"),
            "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
  EXPECT_EQ(sha("a", "bc"), sha("abc"));
  EXPECT_EQ(sha("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq"),
            "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1");
}

TEST(Primitives, X25519Rfc7748) {
  EXPECT_EQ(x25519("a546e36bf0527c9d3b16154b82465edd62144c0ac1fc5a18506a2244ba449ac4",
                   "e6db6867583030db3594c1a424b15f7c726624ec26b3353b10a903a6d0ab1c4c"),
            "c3da55379de9c6908e94ea4df28d084f32eccf03491c71f754b4075577a28552");
  EXPECT_EQ(x25519("4b66e9d4d1b4673c5ad22691957d6af5c11b6421e0ea01d42ca4169e7918ba0d",
                   "e5210f12786811d3f4b7959d0538ae2c31dbe7106fc03c3efc4cd549c715a493"),
            "95cbde9476e8907d7aade45cb4b873f88b595a68799fa152e6f8f7647aac7957");
  const std::string
      alice = "77076d0a7318a57d3c16c17251b26645df4c2f87ebc0992ab177fba51db92c2a",
      bob = "5dab087e624a8a4b79e17f8b83800ee66f3bb1292618b6fd1c2f8b27ff88e0eb";
  uint8_t pub[32];
  auto a = hex(alice);
  ASSERT_EQ(tpp_test_x25519_public(a.data(), pub), TPP_LINK_CRYPTO_OK);
  EXPECT_EQ(str(pub, 32),
            "8520f0098930a754748b7ddcb43ef75a0dbf3a0d26381af4eba4a98eaa9b4e6a");
  EXPECT_EQ(
      x25519(alice, "de9edb7d7b7dc1b4d35b61c2ece435373f8343c85b78674dadfc7e146f882b4f"),
      "4a5d9d5ba4ce2de1728e3bf480350f25e07e21c947d19e3376f09b3c1e161742");
  EXPECT_EQ(
      x25519(bob, "8520f0098930a754748b7ddcb43ef75a0dbf3a0d26381af4eba4a98eaa9b4e6a"),
      "4a5d9d5ba4ce2de1728e3bf480350f25e07e21c947d19e3376f09b3c1e161742");
}

TEST(Primitives, X25519OfALowOrderPointIsAllZeroAndLinkMustCheckIt) {
  EXPECT_EQ(x25519("77076d0a7318a57d3c16c17251b26645df4c2f87ebc0992ab177fba51db92c2a",
                   std::string(64, '0')),
            std::string(64, '0'));
}

TEST(Primitives, KeypairGivesAMatchingPairEveryTime) {
  uint8_t p1[32], q1[32], p2[32], q2[32], again[32];
  ASSERT_EQ(C()->keypair(C()->user, p1, q1), TPP_LINK_CRYPTO_OK);
  ASSERT_EQ(C()->keypair(C()->user, p2, q2), TPP_LINK_CRYPTO_OK);
  EXPECT_NE(0, std::memcmp(p1, p2, 32));
  ASSERT_EQ(tpp_test_x25519_public(p1, again), TPP_LINK_CRYPTO_OK);
  EXPECT_EQ(0, std::memcmp(q1, again, 32));
}

const char kText[] =
    "Ladies and Gentlemen of the class of '99: If I could offer you only one tip for the "
    "future, sunscreen would be it.";
const char kCt[] =
    "d31a8d34648e60db7b86afbc53ef7ec2a4aded51296e08fea9e2b5a736ee62d63dbea45e8ca9671282fa"
    "fb69da92728b1a71de0a9e060b2905d6a5b67ecd3b3692ddbd7f2d778b8c9803aee328"
    "091b58fab324e4fad675945585808b4831d7bc3ff4def08e4b7a9de576d26586cec64b6116";

TEST(Primitives, ChaCha20Poly1305Rfc8439) {
  const auto key =
                 hex("808182838485868788898a8b8c8d8e8f909192939495969798999a9b9c9d9e9f"),
             nonce = hex("070000004041424344454647"),
             ad = hex("50515253c0c1c2c3c4c5c6c7");
  std::vector<uint8_t> pt = bytes(kText), out(pt.size() + 16), back(pt.size());
  ASSERT_EQ(C()->seal(C()->user, key.data(), nonce.data(), ad.data(), 12, pt.data(),
                      static_cast<uint32_t>(pt.size()), out.data()),
            TPP_LINK_CRYPTO_OK);
  EXPECT_EQ(str(out), std::string(kCt) + "1ae10b594f09e26a7e902ecbd0600691");
  ASSERT_EQ(C()->open(C()->user, key.data(), nonce.data(), ad.data(), 12, out.data(),
                      static_cast<uint32_t>(pt.size()), back.data()),
            TPP_LINK_CRYPTO_OK);
  EXPECT_EQ(back, pt);
  std::vector<uint8_t> inplace = pt;
  inplace.resize(pt.size() + 16);
  ASSERT_EQ(C()->seal(C()->user, key.data(), nonce.data(), ad.data(), 12, inplace.data(),
                      static_cast<uint32_t>(pt.size()), inplace.data()),
            TPP_LINK_CRYPTO_OK);
  EXPECT_EQ(inplace, out);
  ASSERT_EQ(C()->open(C()->user, key.data(), nonce.data(), ad.data(), 12, inplace.data(),
                      static_cast<uint32_t>(pt.size()), inplace.data()),
            TPP_LINK_CRYPTO_OK);
  EXPECT_EQ(0, std::memcmp(inplace.data(), pt.data(), pt.size()));
}

TEST(Primitives, OpenRefusesAChangedTagCiphertextAssociatedDataKeyAndNonce) {
  const auto key =
                 hex("808182838485868788898a8b8c8d8e8f909192939495969798999a9b9c9d9e9f"),
             nonce = hex("070000004041424344454647"),
             ad = hex("50515253c0c1c2c3c4c5c6c7");
  const std::vector<uint8_t> good =
      hex(std::string(kCt) + "1ae10b594f09e26a7e902ecbd0600691");
  std::vector<uint8_t> back(114);
  const auto try_open = [&](std::vector<uint8_t> in, std::vector<uint8_t> k,
                            std::vector<uint8_t> n, std::vector<uint8_t> a) {
    return C()->open(C()->user, k.data(), n.data(), a.data(),
                     static_cast<uint32_t>(a.size()), in.data(), 114, back.data());
  };
  EXPECT_EQ(try_open(good, key, nonce, ad), TPP_LINK_CRYPTO_OK);
  auto bad = good;
  bad[114] ^= 1;
  EXPECT_EQ(try_open(bad, key, nonce, ad), TPP_LINK_CRYPTO_E_AUTH);
  bad = good;
  bad[0] ^= 1;
  EXPECT_EQ(try_open(bad, key, nonce, ad), TPP_LINK_CRYPTO_E_AUTH);
  auto k2 = key;
  k2[0] ^= 1;
  EXPECT_EQ(try_open(good, k2, nonce, ad), TPP_LINK_CRYPTO_E_AUTH);
  auto n2 = nonce;
  n2[11] ^= 1;
  EXPECT_EQ(try_open(good, key, n2, ad), TPP_LINK_CRYPTO_E_AUTH);
  auto a2 = ad;
  a2[0] ^= 1;
  EXPECT_EQ(try_open(good, key, nonce, a2), TPP_LINK_CRYPTO_E_AUTH);
}

TEST(Primitives, HmacSha256Rfc4231) {
  EXPECT_EQ(mac(hex("0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b"), bytes("Hi There")),
            "b0344c61d8db38535ca8afceaf0bf12b881dc200c9833da726e9376c2e32cff7");
  EXPECT_EQ(mac(bytes("Jefe"), bytes("what do ya want for nothing?")),
            "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843");
  EXPECT_EQ(mac(std::vector<uint8_t>(20, 0xaa), std::vector<uint8_t>(50, 0xdd)),
            "773ea91e36800e46854db8ebd09181a72959098b3ef8c122d9635514ced565fe");
  EXPECT_EQ(mac(std::vector<uint8_t>(131, 0xaa),
                bytes("Test Using Larger Than Block-Size Key - Hash Key First")),
            "60e431591ee0b67f0d8a26aacbf5b77f8e0bc6213728c5140546040f0ee37f54");
  EXPECT_EQ(mac(bytes("Jefe"), bytes("what do ya "), bytes("want for nothing?")),
            mac(bytes("Jefe"), bytes("what do ya want for nothing?")));
}

TEST(Primitives, HkdfOfRfc5869CaseThreeFromTheTwoPartHmac) {
  const auto ikm = std::vector<uint8_t>(22, 0x0b);
  const std::string prk = mac({}, ikm);
  EXPECT_EQ(prk, "19ef24a32c717b167f33a91d6f648bdf96596776afdb6377ac434c1c293ccb04");
  const auto t1 = mac(hex(prk), hex("01"));
  const auto t2 = mac(hex(prk), hex(t1), hex("02"));
  EXPECT_EQ(t1 + t2.substr(0, 20),
            "8da4e775a563c18f715f802a063c5a31b8a11f5c5ee1879ec3454e5f3c738d2d9d201395faa4"
            "b61a96c8");
}

// The core computes in place (MixHash writes h over its own input, the HKDF keeps its
// temporary key in an output): the output of hash and hmac may be the buffer of any
// input.
TEST(Primitives, HashAndHmacMayWriteOverAnInput) {
  const std::vector<uint8_t>
      key = hex("0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b0b"),
      msg = bytes("Hi There");
  std::vector<uint8_t> a(32, 7), b = bytes("0123456789abcdef0123456789abcdef");
  uint8_t want[32];
  ASSERT_EQ(C()->hash(C()->user, a.data(), 32, msg.data(),
                      static_cast<uint32_t>(msg.size()), want),
            TPP_LINK_CRYPTO_OK);
  ASSERT_EQ(C()->hash(C()->user, a.data(), 32, msg.data(),
                      static_cast<uint32_t>(msg.size()), a.data()),
            TPP_LINK_CRYPTO_OK);
  EXPECT_EQ(str(a.data(), 32), str(want, 32));
  std::vector<uint8_t> k1(key.begin(), key.begin() + 32), k2 = k1, k3 = k1, m1(32, 5),
                                                          m2(32, 5);
  ASSERT_EQ(C()->hmac(C()->user, k1.data(), 32, m1.data(), 32, b.data(), 32, want),
            TPP_LINK_CRYPTO_OK);
  ASSERT_EQ(C()->hmac(C()->user, k1.data(), 32, m1.data(), 32, b.data(), 32, k1.data()),
            TPP_LINK_CRYPTO_OK);  // out is the key
  EXPECT_EQ(str(k1.data(), 32), str(want, 32));
  ASSERT_EQ(C()->hmac(C()->user, k2.data(), 32, m1.data(), 32, b.data(), 32, m1.data()),
            TPP_LINK_CRYPTO_OK);  // out is the first part
  EXPECT_EQ(str(m1.data(), 32), str(want, 32));
  ASSERT_EQ(C()->hmac(C()->user, k3.data(), 32, m2.data(), 32, b.data(), 32, b.data()),
            TPP_LINK_CRYPTO_OK);  // out is the second part
  EXPECT_EQ(str(b.data(), 32), str(want, 32));
}

TEST(Primitives, EqualAndWipe) {
  uint8_t a[4] = {1, 2, 3, 4}, b[4] = {1, 2, 3, 4};
  EXPECT_EQ(C()->equal(C()->user, a, b, 4), 1);
  b[3] = 5;
  EXPECT_EQ(C()->equal(C()->user, a, b, 4), 0);
  C()->wipe(C()->user, a, 4);
  EXPECT_EQ(a[0] | a[1] | a[2] | a[3], 0);
}

}  // namespace
