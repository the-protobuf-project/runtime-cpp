// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/uart/termios/uart_test.cc The termios port of the UART
 * port: open, adopt, read, write, wait and close over a pseudo-terminal; wait returns
 * early when bytes arrive and at the time otherwise. @ingroup link_stacks */
#include <fcntl.h>
#include <unistd.h>

#include <cerrno>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <functional>
#include <thread>
#include <vector>

#include "gtest/gtest.h"
#include "link/platforms/os/os.h"
#include "link/platforms/stacks/uart/termios/termios.h"
#include "tpp/link/codes.h"

namespace {

// The master side of a pty and the slave device that a second UART opens by its path.
struct Line {
  Line() {
    EXPECT_EQ(tpp_uart_termios_open_pty(&master, path, sizeof path), TPP_LINK_OK);
    EXPECT_EQ(tpp_uart_open(&slave, path), TPP_LINK_OK);
  }
  ~Line() {
    tpp_uart_close(&slave);
    tpp_uart_close(&master);
  }
  tpp_uart master = {}, slave = {};
  char path[128] = {};
};

// Reads until n bytes came or about two seconds passed.
std::vector<std::uint8_t> ReadN(tpp_uart& u, std::size_t n) {
  std::vector<std::uint8_t> got;
  for (int i = 0; i < 2000 && got.size() < n; i++) {
    std::uint8_t buf[64];
    std::uint32_t len = 0;
    EXPECT_EQ(tpp_uart_read(&u, buf, sizeof buf, &len), TPP_LINK_OK);
    got.insert(got.end(), buf, buf + len);
    if (len == 0) {
      usleep(1000);
    }
  }
  return got;
}

/// The milliseconds f took.
std::uint64_t Took(const std::function<void()>& f) {
  const std::uint64_t t0 = tpp_os_now_ms();
  f();
  return tpp_os_now_ms() - t0;
}

TEST(Termios, BytesGoBothWaysAndNothingIsLengthZero) {
  Line l;
  std::uint8_t buf[8];
  std::uint32_t len = 9, taken = 0;
  EXPECT_EQ(tpp_uart_read(&l.slave, buf, sizeof buf, &len), TPP_LINK_OK);
  EXPECT_EQ(len, 0U);
  const std::uint8_t ping[] = {1, 2,    3,   0xFF,
                               0, 0x0D, 0x0A};  // raw: nothing is translated
  ASSERT_EQ(tpp_uart_write(&l.master, ping, sizeof ping, &taken), TPP_LINK_OK);
  EXPECT_EQ(taken, sizeof ping);
  EXPECT_EQ(ReadN(l.slave, sizeof ping),
            std::vector<std::uint8_t>(ping, ping + sizeof ping));
  ASSERT_EQ(tpp_uart_write(&l.slave, ping, 3, &taken), TPP_LINK_OK);
  EXPECT_EQ(ReadN(l.master, 3), std::vector<std::uint8_t>(ping, ping + 3));
}

TEST(Termios, AFullLineTakesWhatItCanAndSaysSo) {
  Line l;
  std::vector<std::uint8_t> big(1 << 20, 0x5A);
  std::uint32_t taken = 0;
  ASSERT_EQ(tpp_uart_write(&l.master, big.data(), static_cast<std::uint32_t>(big.size()),
                           &taken),
            TPP_LINK_OK);
  EXPECT_GT(taken, 0U);
  EXPECT_LT(taken, big.size());
}

TEST(Termios, WaitReturnsAtTheTimeWhenNothingComesAndAtOnceWhenItHasPassed) {
  Line l;
  const std::uint64_t until = tpp_os_now_ms() + 150;
  const std::uint64_t took =
      Took([&] { EXPECT_EQ(tpp_uart_wait(&l.slave, until), TPP_LINK_OK); });
  EXPECT_GE(tpp_os_now_ms(), until);
  EXPECT_GE(took, 140U);
  EXPECT_LT(took, 1500U);
  const std::uint64_t passed =
      Took([&] { EXPECT_EQ(tpp_uart_wait(&l.slave, 0), TPP_LINK_OK); });
  EXPECT_LT(passed, 500U);
}

TEST(Termios, WaitReturnsEarlyWhenBytesArriveAndAtOnceWhileTheyAreThere) {
  Line l;
  std::thread writer([&] {
    std::this_thread::sleep_for(std::chrono::milliseconds(80));
    std::uint32_t taken = 0;
    const std::uint8_t b = 7;
    tpp_uart_write(&l.master, &b, 1, &taken);
  });
  const std::uint64_t took = Took([&] {
    EXPECT_EQ(tpp_uart_wait(&l.slave, UINT64_MAX), TPP_LINK_OK);
  });  // for ever, but not for long
  writer.join();
  EXPECT_GE(took, 60U);
  EXPECT_LT(took, 1500U);
  const std::uint64_t there = Took(
      [&] { EXPECT_EQ(tpp_uart_wait(&l.slave, tpp_os_now_ms() + 5000), TPP_LINK_OK); });
  EXPECT_LT(there, 500U);  // the byte is still there
  EXPECT_EQ(ReadN(l.slave, 1), std::vector<std::uint8_t>{7});
}

TEST(Termios, AdoptUsesADescriptorAndLeavesItOpenAtClose) {
  const Line l;
  tpp_uart a = {};
  const int fd = tpp_uart_handle(&l.slave);
  ASSERT_EQ(tpp_uart_adopt(&a, fd), TPP_LINK_OK);
  EXPECT_EQ(tpp_uart_handle(&a), fd);
  tpp_uart_close(&a);
  EXPECT_EQ(tpp_uart_handle(&a), -1);
  EXPECT_NE(fcntl(fd, F_GETFD), -1);  // still the caller's
  int pipefd[2];
  ASSERT_EQ(pipe(pipefd), 0);
  fcntl(pipefd[0], F_SETFL, fcntl(pipefd[0], F_GETFL, 0) | O_NONBLOCK);
  const int blocking = open("/dev/ptmx", O_RDWR | O_NOCTTY);
  for (const int bad : {-1, 999, pipefd[0], blocking}) {
    EXPECT_EQ(tpp_uart_adopt(&a, bad), TPP_LINK_E_INVALID_ARGUMENT) << bad;
  }
  EXPECT_EQ(tpp_uart_adopt(nullptr, fd), TPP_LINK_E_INVALID_ARGUMENT);
  close(pipefd[0]);
  close(pipefd[1]);
  close(blocking);
}

TEST(Termios, RefusalsNameTheirCodeAndTheErrnoAndCloseIsHarmless) {
  tpp_uart u = {};
  EXPECT_EQ(tpp_uart_open(&u, nullptr), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_uart_open(nullptr, "/dev/null"), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_uart_open(&u, "/dev/does/not/exist"), TPP_LINK_E_IO);
  EXPECT_EQ(tpp_uart_error(&u), ENOENT);
  EXPECT_EQ(tpp_uart_open(&u, "/dev/null"), TPP_LINK_E_IO);  // opens, but is no tty
  EXPECT_NE(tpp_uart_error(&u), 0);
  EXPECT_EQ(tpp_uart_handle(&u), -1);
  std::uint8_t buf[4];
  std::uint32_t len = 5, taken = 5;
  EXPECT_EQ(tpp_uart_read(&u, buf, sizeof buf, &len), TPP_LINK_E_BAD_STATE);
  EXPECT_EQ(len, 0U);
  EXPECT_EQ(tpp_uart_write(&u, buf, sizeof buf, &taken), TPP_LINK_E_BAD_STATE);
  EXPECT_EQ(tpp_uart_wait(&u, 0), TPP_LINK_E_BAD_STATE);
  EXPECT_EQ(tpp_uart_read(&u, nullptr, sizeof buf, &len), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_uart_wait(nullptr, 0), TPP_LINK_E_INVALID_ARGUMENT);
  tpp_uart zero = {};  // a zeroed UART is closed, not descriptor 0
  EXPECT_EQ(tpp_uart_handle(&zero), -1);
  tpp_uart_close(&zero);
  tpp_uart_close(&u);
  tpp_uart_close(&u);
  tpp_uart_close(nullptr);
  char tiny[4];
  EXPECT_EQ(tpp_uart_termios_open_pty(&u, tiny, sizeof tiny),
            TPP_LINK_E_BUFFER_TOO_SMALL);
  EXPECT_EQ(tpp_uart_termios_open_pty(&u, nullptr, 8), TPP_LINK_E_INVALID_ARGUMENT);
}

}  // namespace
