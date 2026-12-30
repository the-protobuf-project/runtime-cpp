// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/serial/pty_test.cc The pty serial line: bytes both ways with split
 * writes, raw bytes, backpressure without loss, bad arguments, and many processes opening
 * a pty at once. @ingroup link_serial */
#include <sys/wait.h>
#include <unistd.h>

#include <cstdint>

#include "gtest/gtest.h"
#include "link/drivers/serial/pty.h"
#include "link/tests/support/host.h"

namespace {

using host_test::Bytes;
using host_test::Guarded;

// A master and a device opened on its slave path.
struct Line {
  explicit Line(std::uint32_t tx_cap = 4096) : txa(tx_cap), txb(tx_cap) {
    const tpp_host_pty_config ca = {0, txa.data(), tx_cap};
    const tpp_host_pty_config cb = {0, txb.data(), tx_cap};
    char name[128] = {};
    EXPECT_EQ(tpp_host_pty_open_master(&a, &ca, name, sizeof name), TPP_LINK_OK);
    EXPECT_EQ(tpp_host_pty_open_device(&b, &cb, name), TPP_LINK_OK);
    EXPECT_EQ(tpp_host_pty_ops(&a, &oa), TPP_LINK_OK);
    EXPECT_EQ(tpp_host_pty_ops(&b, &ob), TPP_LINK_OK);
  }
  ~Line() {
    tpp_host_pty_close(&a);
    tpp_host_pty_close(&b);
  }
  Bytes txa, txb;
  tpp_host_pty a = {}, b = {};
  tpp_link_transport_ops oa = {}, ob = {};
};

/// Sends unit u through the transport o.
std::int32_t Send(const tpp_link_transport_ops& o, const Bytes& u) {
  return o.send(o.user, u.data(), static_cast<std::uint32_t>(u.size()));
}

// Read from o in chunks of at most cap until want bytes came or about two seconds passed;
// flushes pending writes too.
Bytes ReadAll(const tpp_link_transport_ops& o, std::size_t want, std::uint32_t cap,
              tpp_host_pty* flush = nullptr) {
  Guarded g(cap);
  Bytes got;
  for (int i = 0; i < 4000 && got.size() < want; i++) {
    std::uint32_t len = 0;
    EXPECT_EQ(o.receive(o.user, g.data(), cap, &len), TPP_LINK_OK);
    EXPECT_LE(len, cap);
    Bytes chunk = g.Copy(len);
    got.insert(got.end(), chunk.begin(), chunk.end());
    if (flush != nullptr) {
      tpp_host_pty_flush(flush);
    }
    if (len == 0) {
      usleep(500);
    }
  }
  EXPECT_TRUE(g.intact());
  return got;
}

TEST(Pty, StatesOrderedOnly) {
  const Line l;
  EXPECT_EQ(l.oa.flags, static_cast<std::uint32_t>(TPP_LINK_T_ORDERED));
  EXPECT_EQ(l.ob.flags, static_cast<std::uint32_t>(TPP_LINK_T_ORDERED));
  EXPECT_EQ(l.oa.mtu, TPP_HOST_PTY_DEFAULT_MTU);
}

TEST(Pty, SplitWritesArriveAsOneStreamBothWays) {
  const Line l;
  Bytes all(256);  // every byte value: nothing may be translated, echoed or swallowed
  for (std::size_t i = 0; i < all.size(); i++) {
    all[i] = static_cast<std::uint8_t>(i);
  }
  const std::size_t cuts[] = {0, 1, 7, 100, 101, 256};
  for (int i = 0; i < 5; i++) {
    Bytes part(all.begin() + static_cast<std::ptrdiff_t>(cuts[i]),
               all.begin() + static_cast<std::ptrdiff_t>(cuts[i + 1]));
    ASSERT_EQ(Send(l.oa, part), TPP_LINK_OK);
  }
  EXPECT_EQ(ReadAll(l.ob, all.size(), 13), all);
  ASSERT_EQ(Send(l.ob, Bytes(all.begin(), all.begin() + 90)), TPP_LINK_OK);
  ASSERT_EQ(Send(l.ob, Bytes(all.begin() + 90, all.end())), TPP_LINK_OK);
  EXPECT_EQ(ReadAll(l.oa, all.size(), 64), all);
  EXPECT_EQ(tpp_host_pty_pending(&l.a), 0U);
}

TEST(Pty, FullLineSaysWouldBlockAndLosesNothing) {
  Line l(512);
  Bytes sent;
  std::uint32_t blocked_at = 0;
  for (std::uint32_t i = 0; i < 2000 && blocked_at == 0; i++) {
    Bytes u(100, static_cast<std::uint8_t>(i));
    std::int32_t rc = Send(l.oa, u);
    if (rc == TPP_LINK_E_WOULD_BLOCK) {
      blocked_at = i + 1;
    } else {
      ASSERT_EQ(rc, TPP_LINK_OK);
      sent.insert(sent.end(), u.begin(), u.end());
    }
  }
  ASSERT_NE(blocked_at, 0U) << "the line never filled";
  EXPECT_GT(tpp_host_pty_pending(&l.a), 0U);
  EXPECT_EQ(ReadAll(l.ob, sent.size(), 100, &l.a),
            sent);  // everything accepted arrives, in order
  EXPECT_EQ(tpp_host_pty_pending(&l.a), 0U);
  EXPECT_EQ(Send(l.oa, Bytes(100, 1)), TPP_LINK_OK);  // room again
}

TEST(Pty, BadArguments) {
  const Line l(64);
  EXPECT_EQ(Send(l.oa, Bytes(65, 1)),
            TPP_LINK_E_INVALID_ARGUMENT);  // above the tx buffer
  EXPECT_EQ(l.oa.send(l.oa.user, Bytes(4, 1).data(), 0), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(l.oa.receive(l.oa.user, nullptr, 0, nullptr), TPP_LINK_E_INVALID_ARGUMENT);
  Bytes tx(64);
  tpp_host_pty_config c = {0, tx.data(), 64};
  tpp_host_pty p = {};
  char name[4] = {};
  EXPECT_EQ(tpp_host_pty_open_master(&p, &c, name, sizeof name),
            TPP_LINK_E_BUFFER_TOO_SMALL);
  EXPECT_EQ(tpp_host_pty_open_device(&p, &c, "/dev/does/not/exist"),
            TPP_LINK_E_BAD_STATE);
  EXPECT_EQ(tpp_host_pty_open_device(&p, &c, nullptr), TPP_LINK_E_INVALID_ARGUMENT);
  c.mtu = 19;
  EXPECT_EQ(tpp_host_pty_open_device(&p, &c, "/dev/null"), TPP_LINK_E_INVALID_ARGUMENT);
  c.mtu = 0;
  c.tx_cap = 0;
  EXPECT_EQ(tpp_host_pty_open_device(&p, &c, "/dev/null"), TPP_LINK_E_INVALID_ARGUMENT);
  tpp_host_pty_close(&p);
  tpp_host_pty_close(&p);
  tpp_link_transport_ops o = {};
  EXPECT_EQ(tpp_host_pty_ops(&p, &o), TPP_LINK_E_BAD_STATE);
}

// Processes that open ptys at the same moment: macOS refuses one now and then with an
// errno that is no errno, and the open asks again. A child counts its failures and tells
// it in its exit status; a pty of a child is closed before the next, so the number of
// ptys stays small.
TEST(Pty, ManyProcessesOpenMastersAtTheSameTime) {
  constexpr int kChildren = 4, kOpens = 500;
  pid_t pids[kChildren] = {};
  for (pid_t& pid : pids) {
    pid = fork();
    ASSERT_GE(pid, 0);
    if (pid == 0) {
      std::uint8_t tx[16] = {};
      const tpp_host_pty_config c = {0, tx, sizeof tx};
      int failed = 0;
      for (int i = 0; i < kOpens; i++) {
        tpp_host_pty p = {};
        char name[128] = {};
        failed |=
            tpp_host_pty_open_master(&p, &c, name, sizeof name) != TPP_LINK_OK ? 1 : 0;
        tpp_host_pty_close(&p);
      }
      _exit(failed);
    }
  }
  for (const pid_t pid : pids) {
    int status = 0;
    ASSERT_EQ(waitpid(pid, &status, 0), pid);
    EXPECT_TRUE(WIFEXITED(status) && WEXITSTATUS(status) == 0)
        << "a child could not open a pty";
  }
}

}  // namespace
