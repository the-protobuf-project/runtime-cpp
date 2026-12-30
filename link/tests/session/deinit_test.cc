// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/session/deinit_test.cc After tpp_link_deinit the block is the
 * caller's again: a call with the stale handle must not write into it (api.md section 4).
 * @ingroup link_tests */
#include <cstddef>
#include <cstdint>
#include <vector>

#include "gtest/gtest.h"
#include "tpp/link.h"

namespace {

const std::uint8_t kCodecs[1] = {TPP_LINK_CODEC_PROTOBUF};

/// A valid configuration: BLE, packet 244, unit 20, every size at its default.
tpp_link_config Config() {
  tpp_link_config c = {};
  c.struct_size = sizeof(c);
  c.abi_version = TPP_LINK_ABI_VERSION;
  c.codecs = kCodecs;
  c.codecs_len = 1;
  c.transport_flags = TPP_LINK_T_BOUNDARIES | TPP_LINK_T_INTEGRITY | TPP_LINK_T_ORDERED |
                      TPP_LINK_T_RELIABLE;
  c.max_packet = 244;
  c.mtu = 20;
  return c;
}

/// Caller memory of one link, in 8-byte words.
class Block {
 public:
  /// Makes bytes bytes of zeroed, aligned memory.
  explicit Block(std::uint32_t bytes)
      : words_((bytes + 7U) / 8U + 1U, 0U), bytes_(bytes) {}
  /// The memory.
  void* data() {
    return words_.data();
  }
  /// Its size in bytes.
  std::uint32_t size() const {
    return bytes_;
  }
  /// The memory as bytes.
  std::uint8_t* bytes() {
    return reinterpret_cast<std::uint8_t*>(words_.data());
  }

 private:
  /// The memory.
  std::vector<std::uint64_t> words_;
  /// The size in bytes.
  std::uint32_t bytes_;
};

// A call with a stale handle (the block may be the caller's again) must not write into
// it: every entry point answers BAD_STATE.
TEST(Deinit, AStaleHandleWritesNothingAndEveryEntryPointRefusesIt) {
  const tpp_link_config cfg = Config();
  Block block(tpp_link_state_size(&cfg));
  tpp_link* l = nullptr;
  ASSERT_EQ(tpp_link_init(block.data(), block.size(), &cfg, &l), TPP_LINK_OK);
  ASSERT_EQ(tpp_link_deinit(l), TPP_LINK_OK);
  const std::vector<std::uint8_t> before(block.bytes(), block.bytes() + block.size());
  std::uint8_t unit[600] = {};
  std::uint32_t n = 99, id = 0;
  tpp_link_publish_args pub = {};
  pub.struct_size = sizeof(pub);
  pub.abi_version = TPP_LINK_ABI_VERSION;
  pub.channel = 1;
  pub.id = 32;
  tpp_link_call_args call = {};
  call.struct_size = sizeof(call);
  call.abi_version = TPP_LINK_ABI_VERSION;
  call.channel = 1;
  call.id = 32;
  call.deadline_ms = 100;
  tpp_link_peer_info info = {};
  info.struct_size = sizeof(info);
  info.abi_version = TPP_LINK_ABI_VERSION;
  tpp_link_counters c = {};
  c.struct_size = sizeof(c);
  c.abi_version = TPP_LINK_ABI_VERSION;
  EXPECT_EQ(tpp_link_transport_up(l, 7U, 5000), TPP_LINK_E_BAD_STATE);
  EXPECT_EQ(tpp_link_transport_down(l, 5000), TPP_LINK_E_BAD_STATE);
  EXPECT_EQ(tpp_link_close(l, 0, 5000), TPP_LINK_E_BAD_STATE);
  EXPECT_EQ(tpp_link_receive(l, unit, 3, 5000), TPP_LINK_E_BAD_STATE);
  EXPECT_EQ(tpp_link_tick(l, 5000), TPP_LINK_E_BAD_STATE);
  EXPECT_EQ(tpp_link_poll_send(l, unit, sizeof(unit), &n, 5000), TPP_LINK_E_BAD_STATE);
  EXPECT_EQ(n, 0U);
  EXPECT_EQ(tpp_link_publish(l, &pub, 5000), TPP_LINK_E_BAD_STATE);
  EXPECT_EQ(tpp_link_call(l, &call, &id, 5000), TPP_LINK_E_BAD_STATE);
  EXPECT_EQ(tpp_link_cancel(l, 1, 5000), TPP_LINK_E_BAD_STATE);
  EXPECT_EQ(tpp_link_reply(l, 1, 0, nullptr, 0, 5000), TPP_LINK_E_BAD_STATE);
  EXPECT_EQ(tpp_link_ping(l, nullptr, nullptr, 5000), TPP_LINK_E_BAD_STATE);
  EXPECT_EQ(tpp_link_set_mtu(l, 100, 5000), TPP_LINK_E_BAD_STATE);
  EXPECT_EQ(tpp_link_get_peer_info(l, &info), TPP_LINK_E_BAD_STATE);
  EXPECT_EQ(tpp_link_get_counters(l, &c), TPP_LINK_E_BAD_STATE);
  EXPECT_EQ(tpp_link_deinit(l), TPP_LINK_E_BAD_STATE) << "a second deinit is refused too";
  EXPECT_EQ(tpp_link_get_state(l), static_cast<std::uint32_t>(TPP_LINK_STATE_CLOSED));
  EXPECT_EQ(tpp_link_next_deadline(l), TPP_LINK_NO_DEADLINE);
  EXPECT_EQ(std::vector<std::uint8_t>(block.bytes(), block.bytes() + block.size()),
            before)
      << "not one byte of the block was written";
}

}  // namespace
