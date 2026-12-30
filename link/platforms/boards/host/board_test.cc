// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/boards/host/board_test.cc The nonce source of the board "host"
 * (it was tpp_host_nonce): the operating system's generator, never 0, a different value
 * from call to call, no state kept and no descriptor left open. @ingroup link_boards */
#include <fcntl.h>

#include <cstdint>
#include <set>

#include "board.h"
#include "gtest/gtest.h"
#include "tpp/link.h"

namespace {

// How many descriptors this process has open (the first 1024 numbers are enough for a
// test).
int OpenCount() {
  int n = 0;
  for (int fd = 0; fd < 1024; ++fd) {
    n += fcntl(fd, F_GETFD) != -1 ? 1 : 0;
  }
  return n;
}

TEST(BoardNonce, IsNeverZeroAndDiffersFromCallToCall) {
  std::set<std::uint32_t> seen;
  for (int i = 0; i < 1000; ++i) {
    const std::uint32_t n = tpp_board_nonce(nullptr);
    EXPECT_NE(n, 0U);
    seen.insert(n);
  }
  EXPECT_GE(
      seen.size(),
      998U);  // a repeat of 32 random bits in 1000 draws is about one in nine thousand
}

TEST(BoardNonce, IgnoresItsUserPointerAndHasTheTypeOfTheConfiguration) {
  tpp_link_config c = {};
  c.nonce = TPP_BOARD_NONCE;  // the type of config.nonce
  EXPECT_EQ(c.nonce, tpp_board_nonce);
  int user = 0;
  EXPECT_NE(c.nonce(&user), 0U);
  EXPECT_EQ(user, 0);
}

TEST(BoardNonce, LeavesNoDescriptorOpen) {
  const int before = OpenCount();
  for (int i = 0; i < 2000; ++i) {
    EXPECT_NE(tpp_board_nonce(nullptr), 0U);
  }
  EXPECT_EQ(OpenCount(), before);
}

TEST(BoardUarts, AComputerHasNone) {
  EXPECT_EQ(tpp_board_uart_count, 0U);
  EXPECT_EQ(tpp_board_uarts[0].tx, -1);
}

}  // namespace
