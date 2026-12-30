// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/security/noise_neg_test.cc The Noise object when something is wrong:
 * a wrong key, another prologue, a changed byte, a bad point, an interface that fails.
 * The answers are the ones of spec.md section 10.3: a failed tag, a rejected X25519 value
 * and an all-zero X25519 result are E_AUTH (the SECURE message is answered AUTH); a
 * failing interface is E_CRYPTO and never plain. @ingroup link_tests */
#include <array>
#include <cstring>
#include <vector>

#include <gtest/gtest.h>

#include "fixed_crypto.h"
#include "hex.h"
#include "tpp/link/security/noise.h"

using tpp_sec::FixedCrypto;
using Bytes = std::vector<uint8_t>;
using Key = std::array<uint8_t, 32>;
const Key kZero{};

namespace {

/// A key made from seed: 32 bytes that differ for each seed.
Key key(uint8_t seed) {
  Key k{};
  for (size_t i = 0; i < 32; i++) {
    k[i] = static_cast<uint8_t>(seed + 7 * i);
  }
  return k;
}

// Two sides with their own interfaces; the fixed keys are those of RFC 7748 section 6.1.
struct Pair {
  FixedCrypto ci, cr;
  tpp_link_noise ni{}, nr{};
  Key psk = key(1), psk_r = key(1);
  Bytes pro_i = {1, 2, 3}, pro_r = {1, 2, 3};
  Bytes m1, m2;
  uint32_t len1 = 0, len2 = 0;
  Pair() : m1(48), m2(48) {}
  int32_t step1() {  // initiator writes message 1
    int32_t rc = tpp_link_noise_start(&ni, ci.crypto(), pro_i.data(),
                                      static_cast<uint32_t>(pro_i.size()));
    rc = rc != 0 ? rc : tpp_link_noise_psk(&ni, ci.crypto(), psk.data());
    return rc != 0 ? rc
                   : tpp_link_noise_write1(&ni, ci.crypto(), nullptr, 0, m1.data(), 48,
                                           &len1);
  }
  int32_t read1(const Bytes& in) {  // responder reads it
    uint32_t n = 0;
    uint8_t p[8];
    int32_t rc = tpp_link_noise_start(&nr, cr.crypto(), pro_r.data(),
                                      static_cast<uint32_t>(pro_r.size()));
    rc = rc != 0 ? rc : tpp_link_noise_psk(&nr, cr.crypto(), psk_r.data());
    return rc != 0 ? rc
                   : tpp_link_noise_read1(&nr, cr.crypto(), in.data(),
                                          static_cast<uint32_t>(in.size()), p, 8, &n);
  }
  int32_t write2() {
    return tpp_link_noise_write2(&nr, cr.crypto(), nullptr, 0, m2.data(), 48, &len2);
  }
  int32_t read2(const Bytes& in) {
    uint32_t n = 0;
    uint8_t p[8];
    return tpp_link_noise_read2(&ni, ci.crypto(), in.data(),
                                static_cast<uint32_t>(in.size()), p, 8, &n);
  }
};

/// Gives both ends of p their fixed ephemeral keys.
void seeded(Pair& p) {
  p.ci.push(key(10));
  p.cr.push(key(20));
}

TEST(NoiseNegative, TheHonestRunWorksSoTheOthersMeanSomething) {
  Pair p;
  seeded(p);
  ASSERT_EQ(p.step1(), TPP_LINK_NOISE_OK);
  ASSERT_EQ(p.read1(p.m1), TPP_LINK_NOISE_OK);
  ASSERT_EQ(p.write2(), TPP_LINK_NOISE_OK);
  ASSERT_EQ(p.read2(p.m2), TPP_LINK_NOISE_OK);
  EXPECT_EQ(0, std::memcmp(p.ni.h, p.nr.h, 32));
}

TEST(NoiseNegative, AWrongPreSharedKeyIsAuth) {
  Pair p;
  seeded(p);
  p.psk_r = key(2);
  ASSERT_EQ(p.step1(), 0);
  EXPECT_EQ(p.read1(p.m1), TPP_LINK_NOISE_E_AUTH);
}

TEST(NoiseNegative, AnotherPrologueIsAuth) {
  Pair p;
  seeded(p);
  p.pro_r = {1, 2,
             4};  // a HELLO field that was altered on the way (spec.md section 10.3)
  ASSERT_EQ(p.step1(), 0);
  EXPECT_EQ(p.read1(p.m1), TPP_LINK_NOISE_E_AUTH);
}

TEST(NoiseNegative, EveryByteOfMessageOneAndTwoMatters) {
  for (size_t i = 0; i < 48; i++) {
    Pair p;
    seeded(p);
    ASSERT_EQ(p.step1(), 0);
    Bytes bad = p.m1;
    bad[i] ^= 0x80;
    EXPECT_EQ(p.read1(bad), TPP_LINK_NOISE_E_AUTH) << "message 1, byte " << i;
    Pair q;
    seeded(q);
    ASSERT_EQ(q.step1(), 0);
    ASSERT_EQ(q.read1(q.m1), 0);
    ASSERT_EQ(q.write2(), 0);
    bad = q.m2;
    bad[i] ^= 0x80;
    EXPECT_EQ(q.read2(bad), TPP_LINK_NOISE_E_AUTH) << "message 2, byte " << i;
  }
}

TEST(NoiseNegative, ShortMessagesAreRejectedBeforeAnyCrypto) {
  Pair p;
  seeded(p);
  ASSERT_EQ(p.step1(), 0);
  Bytes cut(p.m1.begin(), p.m1.begin() + 47);
  EXPECT_EQ(p.read1(cut), TPP_LINK_NOISE_E_ARG);
}

TEST(NoiseNegative, AnAllZeroPointFromTheInitiatorIsAuthAtTheResponder) {
  Pair p;
  p.ci.push(key(10),
            &kZero);  // the initiator's e.public is 32 zero bytes, and its tag is right
  p.cr.push(key(20));
  ASSERT_EQ(p.step1(), 0);
  ASSERT_EQ(p.read1(p.m1), 0);  // Noise reads e without a DH
  EXPECT_EQ(p.write2(),
            TPP_LINK_NOISE_E_AUTH);  // DH(e, re) is 32 zero bytes: no message 2 is built
}

TEST(NoiseNegative, AnAllZeroPointFromTheResponderIsAuthAtTheInitiator) {
  Pair p;
  p.ci.push(key(10));
  p.cr.push(key(20), &kZero);
  ASSERT_EQ(p.step1(), 0);
  ASSERT_EQ(p.read1(p.m1), 0);
  ASSERT_EQ(p.write2(),
            0);  // the responder's own DH is fine: only the point that it sends is bad
  EXPECT_EQ(p.read2(p.m2), TPP_LINK_NOISE_E_AUTH);
}

TEST(NoiseNegative, ALibraryThatRejectsThePointIsAuthAndOneThatFailsIsACryptoError) {
  Pair p;
  seeded(p);
  ASSERT_EQ(p.step1(), 0);
  ASSERT_EQ(p.read1(p.m1), 0);
  p.cr.dh_rc = TPP_LINK_CRYPTO_E_REJECTED;
  EXPECT_EQ(p.write2(), TPP_LINK_NOISE_E_AUTH);
  Pair q;
  seeded(q);
  ASSERT_EQ(q.step1(), 0);
  ASSERT_EQ(q.read1(q.m1), 0);
  q.cr.dh_rc = TPP_LINK_CRYPTO_E_FAIL;
  EXPECT_EQ(q.write2(), TPP_LINK_NOISE_E_CRYPTO);
}

TEST(NoiseNegative, NoRandomSourceIsACryptoErrorAndWritesNothing) {
  Pair p;  // no key was queued: keypair fails
  EXPECT_EQ(p.step1(), TPP_LINK_NOISE_E_CRYPTO);
  EXPECT_EQ(p.ci.asked, 1u);
}

TEST(NoiseNegative,
     SplitIntoTheFieldsEAndReGivesTheSameKeys) {  // what the link does: the two keys take
                                                  // the place of e and re, no copy
  Pair p, q;
  seeded(p);
  seeded(q);
  for (Pair* x : {&p, &q}) {
    ASSERT_EQ(x->step1(), 0);
    ASSERT_EQ(x->read1(x->m1), 0);
    ASSERT_EQ(x->write2(), 0);
  }
  uint8_t k1[32], k2[32];
  ASSERT_EQ(tpp_link_noise_split(&p.nr, p.cr.crypto(), k1, k2), 0);
  ASSERT_EQ(tpp_link_noise_split(&q.nr, q.cr.crypto(), q.nr.e, q.nr.re), 0);
  EXPECT_EQ(0, std::memcmp(k1, q.nr.e, 32));
  EXPECT_EQ(0, std::memcmp(k2, q.nr.re, 32));
  EXPECT_EQ(0, std::memcmp(p.nr.h, q.nr.h, 32));
}

TEST(NoiseNegative, SplitWipesTheSecretsAndKeepsTheHash) {
  Pair p;
  seeded(p);
  ASSERT_EQ(p.step1(), 0);
  ASSERT_EQ(p.read1(p.m1), 0);
  ASSERT_EQ(p.write2(), 0);
  uint8_t k1[32], k2[32];
  ASSERT_EQ(tpp_link_noise_split(&p.nr, p.cr.crypto(), k1, k2), 0);
  const uint8_t zero[32] = {0};
  EXPECT_EQ(0, std::memcmp(p.nr.ck, zero, 32));
  EXPECT_EQ(0, std::memcmp(p.nr.k, zero, 32));
  EXPECT_EQ(0, std::memcmp(p.nr.e, zero, 32));  // the private key went after the DH; re
                                                // is the peer's public value and stays
  EXPECT_NE(0, std::memcmp(p.nr.h, zero, 32));
  EXPECT_NE(0, std::memcmp(k1, k2, 32));
}

}  // namespace
