// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/factories/factories_test.cc Two links made by the factories exchange
 * an acknowledged publish and a call, and the one that closes tells the other: ONE body
 * (Exchange) for udp, serial and memory, which differ only in the factory lines of their
 * rig. Then what the factories do on failure and on release. @ingroup link_tests */
#include <fcntl.h>
#include <unistd.h>

#include <cerrno>
#include <chrono>
#include <cstring>
#include <thread>
#include <utility>

#include "gtest/gtest.h"
#include "link/tests/factories/rigs.hpp"
#include "link/tests/support/features.h"
#include "link/tests/support/host.h"
#include "factories_test_rig.hpp"

namespace factories {
namespace {

TEST(Factories, UdpExchangesAcknowledgedPublishAndCall) {
  Exchange<UdpRig>();
}
TEST(Factories, SerialExchangesAcknowledgedPublishAndCall) {
  TPP_SKIP_WITHOUT_STREAM();
  Exchange<SerialRig>();
}
TEST(Factories, MemoryExchangesAcknowledgedPublishAndCall) {
  Exchange<MemoryRig>();
}

// A failure is a Status, leaves the storage empty and reusable, and leaks no descriptor.
TEST(Factories, UdpFailuresLeaveTheStorageEmptyAndReusable) {
  const UdpRig rig;
  Store s;
  std::uint32_t missing = 77;
  int os_error = 0;
  const int before = OpenDescriptors();
  EXPECT_EQ(udp::Connect(s, "nonsense", kConfig).status(), Status::InvalidArgument);
  EXPECT_EQ(udp::Connect(s, nullptr, kConfig).status(), Status::InvalidArgument);
  EXPECT_EQ(udp::Connect(s, "127.0.0.1:9", kConfig,
                         {.bind_address = "192.0.2.1", .os_error = &os_error})
                .status(),
            Status::Io);  // no interface has it
  EXPECT_NE(os_error, 0);
  EXPECT_EQ(udp::Connect(s, "127.0.0.1:9", kConfig,
                         {.require = TPP_LINK_T_RELIABLE | TPP_LINK_T_BOUNDARIES,
                          .missing = &missing})
                .status(),
            Status::Unsupported);
  EXPECT_EQ(missing, static_cast<std::uint32_t>(TPP_LINK_T_RELIABLE));
  EXPECT_EQ(udp::Connect(s, "127.0.0.1:9", kConfig, {.mtu = 5000}).status(),
            Status::Unsupported);
  EXPECT_FALSE(s.in_use());
  EXPECT_EQ(OpenDescriptors(), before);
  ASSERT_TRUE(udp::Connect(s, "127.0.0.1:9", kConfig));  // the same storage, again
  EXPECT_EQ(udp::Connect(s, "127.0.0.1:9", kConfig).status(),
            Status::BadState);  // a storage in use is not overwritten
  EXPECT_EQ(OpenDescriptors(), before + 1);
}

TEST(Factories, SerialFailuresLeaveTheStorageEmptyAndReusable) {
  TPP_SKIP_WITHOUT_STREAM();
  const SerialRig rig;
  ASSERT_TRUE(rig.ok());
  Store s;
  Storage<Limits{.max_packet = 244, .mtu = 244, .max_message = 64}>
      datagrams;  // no frame buffer: a byte stream does not fit
  std::uint32_t missing = 77;
  int os_error = 0;
  const int before = OpenDescriptors();
  EXPECT_EQ(serial::Connect(s, "/dev/does/not/exist", kConfig, {.os_error = &os_error})
                .status(),
            Status::Io);
  EXPECT_EQ(os_error, ENOENT);
  EXPECT_EQ(serial::Connect(s, rig.path(), kConfig,
                            {.require = TPP_LINK_T_RELIABLE, .missing = &missing})
                .status(),
            Status::Unsupported);
  EXPECT_EQ(missing, static_cast<std::uint32_t>(TPP_LINK_T_RELIABLE));
  EXPECT_EQ(
      serial::Connect(datagrams, rig.path(), kConfig, {.missing = &missing}).status(),
      Status::Unsupported);
  EXPECT_EQ(missing, static_cast<std::uint32_t>(TPP_LINK_T_BOUNDARIES));
  EXPECT_EQ(serial::Use(s, -1, kConfig).status(), Status::InvalidArgument);
  EXPECT_FALSE(s.in_use() || datagrams.in_use());
  EXPECT_EQ(OpenDescriptors(), before);
  ASSERT_TRUE(serial::Connect(s, rig.path(), kConfig));
}

TEST(Factories, MemoryFailuresLeaveTheStorageEmptyAndReusable) {
  MemoryRig rig;
  Store s;
  std::uint32_t missing = 77;
  EXPECT_EQ(memory::Connect(s, {rig.wire().a().pair, 2}, kConfig).status(),
            Status::InvalidArgument);
  EXPECT_EQ(memory::Use(s, {nullptr, 0}, kConfig).status(), Status::InvalidArgument);
  EXPECT_EQ(memory::Use(s, rig.wire().a(), kConfig,
                        {.require = TPP_LINK_T_ORDERED, .missing = &missing})
                .status(),
            Status::Unsupported);
  EXPECT_EQ(missing, static_cast<std::uint32_t>(TPP_LINK_T_ORDERED));
  EXPECT_FALSE(s.in_use());
  ASSERT_TRUE(rig.MakeA(s, kConfig));
  s.release();  // Connect took end 0 and closed it
  EXPECT_EQ(rig.MakeA(s, kConfig).status(), Status::BadState);
  ASSERT_TRUE(rig.MakeB(s, kConfig));  // Use left end 1 as it was: again
  s.release();
  ASSERT_TRUE(rig.MakeB(s, kConfig));
}

static constinit Store g_static;  // no constructor runs at start-up

// Storage destroyed after Connect closes the descriptor; after Use it does not.
TEST(Factories, StorageEndedAfterConnectClosesTheSocketAndAfterUseDoesNot) {
  const UdpRig rig;
  const int before = OpenDescriptors();
  ASSERT_TRUE(udp::Connect(g_static, "127.0.0.1:9", kConfig));
  EXPECT_EQ(OpenDescriptors(), before + 1);
  g_static.release();
  EXPECT_EQ(OpenDescriptors(), before);
  const SerialRig line;
  ASSERT_TRUE(line.ok());
  TPP_SKIP_WITHOUT_STREAM();
  {
    Store s;
    ASSERT_TRUE(serial::Use(s, line.master_fd(), kConfig));
  }
  EXPECT_NE(fcntl(line.master_fd(), F_GETFD),
            -1);  // the caller's descriptor is still open
  const int rigged = OpenDescriptors();
  {
    Store s;
    ASSERT_TRUE(serial::Connect(s, line.path(), kConfig));
    EXPECT_EQ(OpenDescriptors(), rigged + 1);
  }
  EXPECT_EQ(OpenDescriptors(), rigged);
}

}  // namespace
}  // namespace factories
