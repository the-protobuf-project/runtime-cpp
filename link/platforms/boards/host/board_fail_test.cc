// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/boards/host/board_fail_test.cc The nonce source of the board
 * "host" when the generator fails: 0, which means "no value now", and no descriptor left
 * open. board.c is built three more times, each with another path in place of
 * /dev/urandom and its function under another name (see BUILD.bazel).
 * @ingroup link_boards */
#include <fcntl.h>

#include <cstdint>

#include "gtest/gtest.h"

extern "C" {
std::uint32_t tpp_board_nonce_missing(
    void* user);  // a path that does not exist: open fails
std::uint32_t tpp_board_nonce_empty(
    void* user);  // /dev/null: open works, read gives no byte
std::uint32_t tpp_board_nonce_zeros(
    void* user);  // /dev/zero: four bytes that are all zero, every time
}

namespace {

/// The number of file descriptors open in the process.
int OpenCount() {
  int n = 0;
  for (int fd = 0; fd < 1024; ++fd) {
    n += fcntl(fd, F_GETFD) != -1 ? 1 : 0;
  }
  return n;
}

TEST(BoardNonceFails, ReturnsZeroAndLeavesNoDescriptorOpen) {
  const int before = OpenCount();
  for (int i = 0; i < 50; ++i) {
    EXPECT_EQ(tpp_board_nonce_missing(nullptr), 0U);
    EXPECT_EQ(tpp_board_nonce_empty(nullptr), 0U);
    EXPECT_EQ(tpp_board_nonce_zeros(nullptr), 0U);  // never a zero handed on as a value
  }
  EXPECT_EQ(OpenCount(), before);
}

}  // namespace
