// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/claim/tests/owner_record_test_rig.hpp The rig of owner_record_test.cpp:
 * its constants, types and helpers, apart from its tests. @ingroup fw_claim */
#ifndef FIRMWARE_CLAIM_TESTS_OWNER_RECORD_TEST_RIG_HPP_
#define FIRMWARE_CLAIM_TESTS_OWNER_RECORD_TEST_RIG_HPP_

#include "claim_rig.hpp"

using tpp::fw::kKeyClaimHold;  ///< Short for tpp::fw::kKeyClaimHold.
using tpp::fw::kKeyOwner;      ///< Short for tpp::fw::kKeyOwner.
using tpp::fw::kKeySettings;   ///< Short for tpp::fw::kKeySettings.
using tpp::fw::Life;           ///< Short for tpp::fw::Life.
using tpp::link::Rpc;          ///< Short for tpp::link::Rpc.
using tpp_fw_test::Up;         ///< Short for tpp_fw_test::Up.
namespace sim = tpp::fw::sim;  ///< Short for tpp::fw::sim.
namespace fv = fwtest::v1;     ///< Short for fwtest::v1.

/// Presses (the button is to ground) or releases the button.
inline void Press(bool down) {
  ASSERT_TRUE(sim::set_input(fv::kButtonPin, down ? 0 : 1));
}
/// A flash with an owner, settings and a hold time of 2 s; the device is off.
inline void Owned() {
  sim::reset();
  Press(false);
  auto r = Up();
  EXPECT_EQ(r->Claim(), 0);
  EXPECT_TRUE(r->store.save_u32(kKeySettings, 7).ok() && r->claim.set_hold_ms(2000).ok());
  r.reset();
  sim::power_loss();
  Press(false);
}
/// The same, and the owner record is one of format 2 with a good check value.
inline void Foreign() {
  Owned();
  std::byte raw[8]{std::byte{2}, std::byte{0x55}, std::byte{0x66}, std::byte{0x77}};
  const std::uint32_t crc = tpp::fw::Crc32({raw, 4});
  for (int i = 0; i < 4; ++i) {
    raw[4 + i] = static_cast<std::byte>((crc >> (8 * i)) & 0xFFu);
  }
  ASSERT_EQ(tpp_hw_store_put(kKeyOwner, raw, sizeof raw), TPP_LINK_OK);
}
/// True when everything of the owner is in the flash.
inline bool Whole() {
  return sim::store_has(kKeyOwner) && sim::store_has(kKeySettings) &&
         sim::store_has(kKeyClaimHold);
}
/// True when nothing of an owner is there.
inline bool Empty() {
  return !sim::store_has(kKeyOwner) && !sim::store_has(kKeySettings) &&
         !sim::store_has(kKeyClaimHold);
}

#endif  // FIRMWARE_CLAIM_TESTS_OWNER_RECORD_TEST_RIG_HPP_
