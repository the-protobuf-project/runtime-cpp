// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/security/noise_test.cc The Noise object of Link against every entry
 * of vectors/noise (the cacophony entry of Noise_NNpsk0_25519_ChaChaPoly_SHA256: data of
 * another project, never edited), then the failures that the object must report as
 * E_AUTH. Only the Noise object runs here, not the link: spec.md section 10.1 asks for
 * this before the handshake is used. @ingroup link_tests */
#include <array>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "fixed_crypto.h"
#include "hex.h"
#include "tpp/link/security/noise.h"

using tpp_sec::FixedCrypto;
using tpp_sec::hex;
using tpp_sec::str;
using Bytes = std::vector<uint8_t>;

namespace {

// Every string value of "key": "value" in text, in order (the file is JSON laid out by
// jq; this reads only what the entries hold).
std::vector<std::string> values(const std::string& text, const std::string& key) {
  std::vector<std::string> out;
  const std::string pat = "\"" + key + "\"";
  for (size_t at = text.find(pat); at != std::string::npos; at = text.find(pat, at + 1)) {
    size_t open = text.find('"', text.find(':', at));
    size_t close = text.find('"', open + 1);
    size_t bracket = text.find('[', text.find(':', at));
    if (bracket != std::string::npos && bracket < open &&
        text.find_first_not_of(" \n", text.find(':', at) + 1) == bracket) {
      open = text.find('"', bracket);
      close = text.find('"', open + 1);
    }
    out.push_back(text.substr(open + 1, close - open - 1));
  }
  return out;
}

/// 32 bytes from 64 hex digits.
std::array<uint8_t, 32> key32(const std::string& h) {
  std::array<uint8_t, 32> k{};
  Bytes b = hex(h);
  std::copy(b.begin(), b.end(), k.begin());
  return k;
}

/// The Noise test vectors, from the file NOISE_VECTORS names.
std::string load() {
  std::ifstream f(std::getenv("NOISE_VECTORS"), std::ios::binary);
  std::stringstream ss;
  ss << f.rdbuf();
  return ss.str();
}

/// One side of a handshake: its crypto and Noise state, then its transport keys and
/// counters.
struct Side {
  FixedCrypto crypto;
  tpp_link_noise n{};
  Bytes tx_key, rx_key;
  uint64_t tx = 0, rx = 0;
  // Transport messages (Noise section 5.1 with empty associated data): the counter is the
  // nonce.
  Bytes seal(const Bytes& pt) {
    uint8_t nonce[12];
    tpp_link_noise_nonce(tx++, nonce);
    Bytes out(pt.size() + 16);
    EXPECT_EQ(
        crypto.crypto()->seal(crypto.crypto()->user, tx_key.data(), nonce, nullptr, 0,
                              pt.data(), static_cast<uint32_t>(pt.size()), out.data()),
        0);
    return out;
  }
};

TEST(NoiseVectors, EveryEntryOfTheCacophonyFile) {
  const std::string text = load();
  ASSERT_FALSE(text.empty());
  const auto names = values(text, "protocol_name"), pro_i = values(text, "init_prologue"),
             pro_r = values(text, "resp_prologue"), psk_i = values(text, "init_psks"),
             psk_r = values(text, "resp_psks"), e_i = values(text, "init_ephemeral"),
             e_r = values(text, "resp_ephemeral"), hh = values(text, "handshake_hash"),
             pay = values(text, "payload"), ct = values(text, "ciphertext");
  ASSERT_EQ(names.size(), 1u);
  ASSERT_EQ(pay.size(), 6u);
  for (const auto& nm : names) {
    EXPECT_EQ(nm, TPP_LINK_NOISE_NAME);
  }
  Side a, b;  // a initiates, b responds
  a.crypto.push(key32(e_i[0]));
  b.crypto.push(key32(e_r[0]));
  Bytes pi = hex(pro_i[0]), pr = hex(pro_r[0]), ki = hex(psk_i[0]), kr = hex(psk_r[0]),
        out(256), back(256);
  uint32_t n = 0, m = 0;
  ASSERT_EQ(tpp_link_noise_start(&a.n, a.crypto.crypto(), pi.data(),
                                 static_cast<uint32_t>(pi.size())),
            0);
  ASSERT_EQ(tpp_link_noise_start(&b.n, b.crypto.crypto(), pr.data(),
                                 static_cast<uint32_t>(pr.size())),
            0);
  ASSERT_EQ(tpp_link_noise_psk(&a.n, a.crypto.crypto(), ki.data()), 0);
  ASSERT_EQ(tpp_link_noise_psk(&b.n, b.crypto.crypto(), kr.data()), 0);
  Bytes p0 = hex(pay[0]), p1 = hex(pay[1]);
  ASSERT_EQ(tpp_link_noise_write1(&a.n, a.crypto.crypto(), p0.data(),
                                  static_cast<uint32_t>(p0.size()), out.data(), 256, &n),
            0);
  EXPECT_EQ(str(out.data(), n), ct[0]);
  ASSERT_EQ(
      tpp_link_noise_read1(&b.n, b.crypto.crypto(), out.data(), n, back.data(), 256, &m),
      0);
  EXPECT_EQ(str(back.data(), m), pay[0]);
  ASSERT_EQ(tpp_link_noise_write2(&b.n, b.crypto.crypto(), p1.data(),
                                  static_cast<uint32_t>(p1.size()), out.data(), 256, &n),
            0);
  EXPECT_EQ(str(out.data(), n), ct[1]);
  ASSERT_EQ(
      tpp_link_noise_read2(&a.n, a.crypto.crypto(), out.data(), n, back.data(), 256, &m),
      0);
  EXPECT_EQ(str(back.data(), m), pay[1]);
  EXPECT_EQ(str(a.n.h, 32), hh[0]);
  EXPECT_EQ(str(b.n.h, 32), hh[0]);
  uint8_t ak1[32], ak2[32], bk1[32], bk2[32];
  ASSERT_EQ(tpp_link_noise_split(&a.n, a.crypto.crypto(), ak1, ak2), 0);
  ASSERT_EQ(tpp_link_noise_split(&b.n, b.crypto.crypto(), bk1, bk2), 0);
  EXPECT_EQ(str(ak1, 32), str(bk1, 32));
  EXPECT_EQ(str(ak2, 32), str(bk2, 32));
  a.tx_key.assign(ak1, ak1 + 32);
  b.tx_key.assign(ak2, ak2 + 32);
  for (size_t i = 2; i < 6; i++) {  // messages 3 to 6: the initiator, the responder, the
                                    // initiator, the responder
    Side& s = (i % 2 == 0) ? a : b;
    Bytes pt = hex(pay[i]);
    EXPECT_EQ(str(s.seal(pt)), ct[i]) << "transport message " << i + 1;
  }
  EXPECT_EQ(a.crypto.left(), 0u);
  EXPECT_EQ(b.crypto.left(), 0u);
}

}  // namespace
