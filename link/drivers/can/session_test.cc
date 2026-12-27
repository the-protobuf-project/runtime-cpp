// Two links over the simulated CAN bus (spec.md 4.8): a session opens, and a publish, a call and a long message cross it, as classic frames and as CAN FD frames.
#include <gtest/gtest.h>

#include "link/drivers/can/can_rig.hpp"

namespace {

using can_test::Rig;

std::vector<std::uint8_t> Bytes(std::size_t n, std::uint8_t seed) {
  std::vector<std::uint8_t> v(n);
  for (std::size_t i = 0; i < n; i++) v[i] = static_cast<std::uint8_t>(seed + i * 7);
  return v;
}

/// Opens a session between two nodes with the given frame flags; both nodes are made in the rig.
void RunSession(std::uint32_t flags, std::uint32_t unit, std::size_t big) {
  Rig rig;
  auto& a = rig.Add(0x100, 0x101, flags, unit);
  auto& b = rig.Add(0x101, 0x100, flags, unit);
  ASSERT_EQ(a.rc, 0);
  ASSERT_EQ(b.rc, 0);
  ASSERT_TRUE(rig.Until([&] { return a.open() && b.open(); }, 5000)) << "the session did not open";
  const auto small = Bytes(30, 1), large = Bytes(big, 9);
  ASSERT_EQ(a.Publish(small, rig.now, true), 0);
  ASSERT_TRUE(rig.Until([&] { return !a.pub_status.empty() && !b.messages.empty(); }, 5000));
  EXPECT_EQ(a.pub_status[0], 0u);
  EXPECT_EQ(b.messages[0], small);
  ASSERT_EQ(b.Call(large, rig.now), 0);
  ASSERT_TRUE(rig.Until([&] { return !b.call_status.empty(); }, 15000)) << "the call did not end";
  EXPECT_EQ(b.call_status[0], 0u);
  EXPECT_EQ(b.answers[0], large);
  for (auto* n : {&a, &b}) {
    EXPECT_EQ(n->ctr().bad_frame + n->ctr().seq + n->ctr().n_as + n->ctr().n_bs + n->ctr().n_cr + n->ctr().n_ar + n->ctr().rx_full, 0u);
  }
}

TEST(CanSession, ClassicPublishAndCall) { RunSession(0, 244, 600); }
TEST(CanSession, ClassicExtendedIdentifiers) { RunSession(TPP_CAN_F_EXT, 100, 300); }
TEST(CanSession, FdPublishAndCall) { RunSession(TPP_CAN_F_FD | TPP_CAN_F_BRS, 244, 600); }
TEST(CanSession, FdLargeUnitUsesTheEscape) { RunSession(TPP_CAN_F_FD, 5000, 4500); }

TEST(CanSession, ReceiverAnnouncesBlockSizeAndStmin) {
  Rig rig;
  auto& a = rig.Add(0x100, 0x101, 0, 244);
  auto& b = rig.Add(0x101, 0x100, 0, 244, 4, 3);  // b receives with BS 4 and STmin 3 ms
  ASSERT_TRUE(rig.Until([&] { return a.open() && b.open(); }, 8000));
  ASSERT_EQ(a.Publish(Bytes(200, 3), rig.now, true), 0);
  ASSERT_TRUE(rig.Until([&] { return !b.messages.empty(); }, 8000));
  EXPECT_EQ(b.messages[0], Bytes(200, 3));
  EXPECT_EQ(a.ctr().n_bs + a.ctr().n_as, 0u);
}

}  // namespace
