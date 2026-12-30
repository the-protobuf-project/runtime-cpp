// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/bluetooth/test/cpp_test.cc The C++ layer: Storage and
 * bluetooth::Memory with the fake stack, Connect and Use returning a Connection, wait,
 * release and a constinit Memory. @ingroup link_bluetooth */
#include <thread>

#include "link/drivers/bluetooth/bluetooth.hpp"
#include "link/drivers/bluetooth/test/rig.h"
#include "link/platforms/os/os.h"

namespace {

using namespace tpp::link;

constexpr Limits kLimits{.max_packet = 244, .mtu = 244, .max_message = 64};
const Config kConfig{.names = {.count = 2, .digest = 0x7E31}, .codecs = {Codec::Raw}};
static constinit bluetooth::Memory<>
    g_memory;  // constant-initialised: no constructor runs at start-up
static constinit Storage<kLimits> g_storage;

/// The number of a Status, to compare with a C code.
std::int32_t Code(Status s) {
  return s.value();
}
/// The number of a Status code, to compare with a C code.
std::int32_t Code(Status::Code c) {
  return static_cast<std::int32_t>(c);
}

/// The tests of the C++ factory bluetooth::Connect over the fake stack.
class Cpp : public bttest::BtTest {};

TEST_F(Cpp,
       ConnectReturnsAConnectionThatOpensAfterTheSubscriptionAndClosingStopsTheStack) {
  bluetooth::Memory<> memory;  // declared first: it ends last, after the storage closed
                               // the conn that lives in it
  Storage<kLimits> storage;
  auto made = bluetooth::Connect(storage, memory, "cpp-test", kConfig);
  ASSERT_TRUE(made);
  const Connection c = made.value();
  EXPECT_TRUE(c.open());
  EXPECT_EQ(fake.name, "cpp-test");
  Arrive();
  for (std::uint64_t t = tpp_os_now_ms(), end = t + 2000;
       tpp_os_now_ms() < end && fake.notifies == 0;) {
    c.pump(tpp_os_now_ms());
  }
  EXPECT_GE(fake.notifies, 1);  // the HELLO went out once the subscription was reported
  c.close();
  EXPECT_FALSE(c.open());
  EXPECT_FALSE(storage.in_use());
  EXPECT_EQ(fake.stops, 1);
  EXPECT_EQ(fake.unbinds, 1);
}

TEST_F(Cpp, UseBorrowsTheStackAndTheStorageGoingOutOfScopeOnlyUnbinds) {
  tpp_bt_port stack = {};
  {
    bluetooth::Memory<> memory;
    Storage<kLimits> storage;
    ASSERT_EQ(Code(bluetooth::Register(stack)), 0);
    const auto made = bluetooth::Use(storage, memory, stack, kConfig);
    ASSERT_TRUE(made);
    EXPECT_EQ(fake.starts, 0);
  }
  EXPECT_EQ(fake.stops, 0);
  EXPECT_EQ(fake.unbinds, 1);
  EXPECT_TRUE(fake.registered);
}

TEST_F(Cpp, AStorageInUseAndAStackThatIsNotRegisteredAreBadState) {
  bluetooth::Memory<> memory, other;  // declared first: it ends last, after the storage
                                      // closed the conn that lives in it
  Storage<kLimits> storage;
  tpp_bt_port stack = {};
  const auto unregistered = bluetooth::Use(storage, memory, stack, kConfig);
  ASSERT_FALSE(unregistered);
  EXPECT_EQ(Code(unregistered.status()), Code(Status::BadState));
  EXPECT_FALSE(storage.in_use());
  const auto first = bluetooth::Connect(storage, memory, "a", kConfig);
  ASSERT_TRUE(first);
  const auto second = bluetooth::Connect(storage, other, "b", kConfig);
  ASSERT_FALSE(second);
  EXPECT_EQ(Code(second.status()), Code(Status::BadState));
  EXPECT_TRUE(storage.in_use());  // the first one is untouched
  EXPECT_EQ(fake.starts, 1);
}

TEST_F(Cpp, ARefusedStackIsIoWithItsCodeAndTheStorageIsFree) {
  bluetooth::Memory<> memory;  // declared first: it ends last, after the storage closed
                               // the conn that lives in it
  Storage<kLimits> storage;
  int os_error = 0;
  fake.FailStart(true);
  const auto made =
      bluetooth::Connect(storage, memory, "x", kConfig, {.os_error = &os_error});
  ASSERT_FALSE(made);
  EXPECT_EQ(Code(made.status()), Code(Status::Io));
  EXPECT_EQ(os_error, 77);
  EXPECT_FALSE(storage.in_use());
  fake.FailStart(false);
  EXPECT_TRUE(bluetooth::Connect(storage, memory, "x", kConfig));
}

TEST_F(Cpp, ANullNameIsRefusedAndTheUnitIsTheSmallerOfTheMemoryAndTheLimits) {
  bluetooth::Memory<100> small;
  Storage<kLimits> storage;
  EXPECT_EQ(Code(bluetooth::Connect(storage, small, nullptr, kConfig).status()),
            Code(Status::InvalidArgument));
  EXPECT_FALSE(storage.in_use());
  EXPECT_EQ(fake.starts, 0);
  ASSERT_TRUE(bluetooth::Connect(
      storage, small, "x",
      kConfig));  // Limits::mtu is 244, the Memory states 100: the link is made for 100
  EXPECT_EQ(fake.preferred_unit, 100U);
  Arrive(517);
}

TEST_F(Cpp, EncryptedReachesThePortAndAMemoryOfAnotherSizeWorks) {
  bluetooth::Memory<514, 64> big;
  Storage<kLimits> storage;
  ASSERT_TRUE(bluetooth::Connect(storage, big, "x", kConfig, {.encrypted = true}));
  EXPECT_EQ(fake.encrypted, 1U);
  EXPECT_EQ(fake.preferred_unit, 514U);
}

TEST_F(Cpp, WaitSleepsUntilTheTimeAndWakesAtOnceForARecord) {
  bluetooth::Memory<> memory;  // declared first: it ends last, after the storage closed
                               // the conn that lives in it
  Storage<kLimits> storage;
  auto made = bluetooth::Connect(storage, memory, "x", kConfig);
  ASSERT_TRUE(made);
  const Connection c = made.value();
  const std::uint64_t t0 = tpp_os_now_ms();
  EXPECT_TRUE(c.wait(t0 + 60).ok());
  EXPECT_GE(tpp_os_now_ms(), t0 + 55U);
  std::thread poster([&] { Arrive(); });
  const std::uint64_t t1 = tpp_os_now_ms();
  EXPECT_TRUE(c.wait(t1 + 5000).ok());
  poster.join();
  EXPECT_LT(tpp_os_now_ms(), t1 + 2000U);  // woken by the records, not by the time
  c.close();
  EXPECT_EQ(Code(c.wait(0)), Code(Status::BadState));
}

TEST_F(Cpp, AConstinitMemoryAndStorageServeAConnection) {
  EXPECT_FALSE(g_storage.in_use());
  auto made = bluetooth::Connect(g_storage, g_memory, "static", kConfig);
  ASSERT_TRUE(made);
  EXPECT_TRUE(made.value().open());
  g_storage.release();
  EXPECT_FALSE(g_storage.in_use());
  EXPECT_TRUE(bluetooth::Connect(g_storage, g_memory, "static",
                                 kConfig));  // the memory is free again
  g_storage.release();
}

}  // namespace
