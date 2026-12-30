// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/security/vec_security.cc vec_security.cc: the security part of a
 * vector case (sec_harness.h) over the host provider: fixed ephemeral keys, a key table,
 * a scratch buffer, the counters. It registers itself when it is linked into a test
 * (alwayslink), so the runner needs no knowledge of the provider. @ingroup link_tests */
#include <array>
#include <cstring>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "counter_hook.h"
#include "fixed_crypto.h"
#include "link/tests/vectors/harness/sec_harness.h"

namespace {

using linkvec::Bytes;
using linkvec::SecCounters;

constexpr std::uint32_t kScratch =
    2048;  // above max_packet - 21 of any case of the vectors

/// The security of the real core for the vector runner: enables it with the keys of the
/// case and reads its counters.
class Harness : public linkvec::SecHarness {
 public:
  std::string Enable(tpp_link* link, const linkvec::LinkKeys& keys) override {
    keys_ = keys.keys;
    scratch_.assign(kScratch, 0);
    tpp_link_security cfg = {};
    cfg.struct_size = sizeof cfg;
    cfg.abi_version = TPP_LINK_SECURITY_ABI_VERSION;
    cfg.crypto = crypto_.crypto();
    cfg.user = this;
    cfg.key_for = &Harness::KeyFor;
    cfg.scratch = scratch_.data();
    cfg.scratch_len = kScratch;
    cfg.key_id = keys.key_id;
    const std::int32_t rc = tpp_link_security_enable(link, &cfg);
    return rc == TPP_LINK_OK ? "" : "returned " + std::to_string(rc);
  }

  void Ephemeral(const Bytes& priv) override {
    std::array<std::uint8_t, 32> k;
    std::memcpy(k.data(), priv.data(), 32);
    crypto_.push(k);
  }

  std::string SetCounter(tpp_link* link, std::uint32_t counter) override {
    return tpp_link_sec_test_counter(link, counter) == TPP_LINK_OK
               ? ""
               : "the link holds no send key (send_counter is legal only while keyed)";
  }

  bool Counters(const tpp_link* link, SecCounters* out) override {
    tpp_link_security_counters c = {};
    c.struct_size = sizeof c;
    c.abi_version = TPP_LINK_SECURITY_ABI_VERSION;
    if (tpp_link_get_security_counters(link, &c) != TPP_LINK_OK) {
      return false;
    }
    out->plain = c.plain, out->no_keys = c.no_keys, out->replay = c.replay,
    out->auth = c.auth;
    return true;
  }

 private:
  static std::int32_t KeyFor(void* user, std::uint32_t id, std::uint8_t key[32]) {
    for (const auto& k : static_cast<Harness*>(user)->keys_) {
      if (k.first == id) {
        std::memcpy(key, k.second.data(), 32);
        return TPP_LINK_OK;
      }
    }
    return TPP_LINK_E_NOT_FOUND;
  }

  tpp_sec::FixedCrypto crypto_;
  std::vector<std::pair<std::uint32_t, Bytes>> keys_;
  std::vector<std::uint8_t> scratch_;
};

/// The harness of the security vectors over this implementation.
std::unique_ptr<linkvec::SecHarness> Make() {
  return std::make_unique<Harness>();
}

const bool kRegistered = (linkvec::RegisterSecurity(&Make), true);

}  // namespace
