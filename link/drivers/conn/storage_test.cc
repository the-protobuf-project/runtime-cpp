// Storage and Connection with a fake transport that owns or borrows a descriptor: a constinit static, owned and borrowed descriptors, close
// twice, a storage used again, a missing fact. The factories of the drivers have their own tests.
#include <fcntl.h>
#include <unistd.h>

#include <cstring>

#include "gtest/gtest.h"
#include "link/drivers/conn/make.hpp"

namespace {

using tpp::link::Limits;
using tpp::link::Storage;

constexpr Limits kLimits{.max_packet = 244, .mtu = 244, .max_message = 64};
static constinit Storage<kLimits> g_static;  // constant-initialised: no constructor runs at start-up

bool IsOpen(int fd) { return fcntl(fd, F_GETFD) != -1; }

// A fake transport: it sends nothing, receives nothing, and its state is one descriptor.
std::int32_t FakeSend(void*, const std::uint8_t*, std::uint32_t) { return TPP_LINK_OK; }
std::int32_t FakeReceive(void*, std::uint8_t*, std::uint32_t, std::uint32_t* len) {
  *len = 0;
  return TPP_LINK_OK;
}
void FakeClose(void* state) { close(*static_cast<int*>(state)); }

// What a driver's attach function does: keep the descriptor in the slot and bind the operations.
void Attach(tpp_link_conn& conn, int fd, bool owned) {
  tpp_link_transport_ops ops = {sizeof ops, TPP_LINK_ABI_VERSION, conn.slot.bytes, FakeSend, FakeReceive, 244, TPP_LINK_T_BOUNDARIES};
  std::memcpy(conn.slot.bytes, &fd, sizeof fd);
  tpp_link_conn_bind(&conn, &ops, FakeClose, owned ? 1 : 0);
}
TEST(Storage, AConstinitStaticIsEmptyAndReleasingItIsHarmless) {
  EXPECT_FALSE(g_static.in_use());
  g_static.release();
  g_static.release();
  EXPECT_EQ(g_static.link(), nullptr);
}

// The part of a C++ Connect after the driver bound its transport: the fake owns or borrows fd.
tpp::link::Result<tpp::link::Connection> Fake(Storage<kLimits>& s, int fd, bool owned, std::uint32_t required = 0, std::uint32_t* missing = nullptr) {
  Attach(s.bare(), fd, owned);
  return tpp::link::detail::Adopt(s, tpp::link::Config{.codecs = {tpp::link::Codec::Raw}}, nullptr, required, missing);
}

TEST(Storage, DestroyedAfterConnectItClosesTheDescriptorAfterUseItDoesNot) {
  for (const bool owned : {true, false}) {
    const int fd = dup(STDIN_FILENO);
    {
      Storage<kLimits> s;
      auto made = Fake(s, fd, owned);
      ASSERT_TRUE(made);
      EXPECT_TRUE(made.value().open());
      EXPECT_TRUE(made.value().status().ok());
      EXPECT_TRUE(IsOpen(fd));
    }
    EXPECT_EQ(IsOpen(fd), !owned);
    if (!owned) close(fd);
  }
}

TEST(Storage, CloseTwiceIsHarmlessAndTheStorageCanBeUsedAgain) {
  Storage<kLimits> s;
  const int fd = dup(STDIN_FILENO);
  auto made = Fake(s, fd, true);
  ASSERT_TRUE(made);
  tpp::link::Connection copy = made.value();
  made.value().close();
  made.value().close();
  EXPECT_FALSE(copy.open());  // every copy sees it
  EXPECT_FALSE(IsOpen(fd));
  EXPECT_EQ(copy.status(), tpp::link::Status::BadState);
  EXPECT_EQ(copy.pump(5), UINT64_MAX);
  const int fd2 = dup(STDIN_FILENO);
  auto again = Fake(s, fd2, true);
  ASSERT_TRUE(again);
  EXPECT_GE(again.value().pump(10), 10U);  // starts the handshake
  EXPECT_EQ(again.value()->state(), tpp::link::State::Hello);
}

TEST(Storage, AMissingFactIsUnsupportedNamesTheBitAndLeavesNothingOpen) {
  Storage<kLimits> s;
  const int fd = dup(STDIN_FILENO);
  std::uint32_t missing = 0;
  auto made = Fake(s, fd, true, TPP_LINK_T_RELIABLE | TPP_LINK_T_BOUNDARIES, &missing);
  EXPECT_EQ(made.status(), tpp::link::Status::Unsupported);
  EXPECT_EQ(missing, static_cast<std::uint32_t>(TPP_LINK_T_RELIABLE));
  EXPECT_FALSE(IsOpen(fd));
  EXPECT_FALSE(s.in_use());
}

}  // namespace
