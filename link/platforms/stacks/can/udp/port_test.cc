// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/can/udp/port_test.cc The UDP CAN port (test only), two
 * ports on 127.0.0.1: frames both ways, the SENT event at the write, FD, a datagram that
 * is no frame, a peer that does not listen, the name and the life of a port, and the
 * wait. @ingroup link_stacks */
#include <gtest/gtest.h>
#include <sys/socket.h>

#include <string>
#include <vector>

#include "link/platforms/stacks/can/udp/udp.h"
#include "tpp/link/codes.h"

namespace {

using Bytes = std::vector<std::uint8_t>;

/// A CAN frame with this identifier, flags and data.
tpp_can_frame Frame(std::uint32_t id, std::uint8_t flags, Bytes data) {
  tpp_can_frame f = {};
  f.id = id;
  f.flags = flags;
  f.len = static_cast<std::uint8_t>(data.size());
  std::copy(data.begin(), data.end(), f.data);
  return f;
}

/// Two ports on 127.0.0.1 that write to each other.
struct Pair {
  Pair() {
    unsigned pa = 0, pb = 0;
    {  // two free ports: open two ports at once so that they differ, note them, close
       // them
      tpp_can x, y;
      EXPECT_EQ(tpp_can_open(&x, "127.0.0.1:0,127.0.0.1:9"), 0);
      EXPECT_EQ(tpp_can_open(&y, "127.0.0.1:0,127.0.0.1:9"), 0);
      pa = tpp_can_udp_port(&x);
      pb = tpp_can_udp_port(&y);
      tpp_can_close(&x);
      tpp_can_close(&y);
    }
    EXPECT_EQ(tpp_can_open(&a, Name(pa, pb).c_str()), 0);
    EXPECT_EQ(tpp_can_open(&b, Name(pb, pa).c_str()), 0);
  }
  ~Pair() {
    tpp_can_close(&a);
    tpp_can_close(&b);
  }
  static std::string Name(unsigned l, unsigned p) {
    return "udp:127.0.0.1:" + std::to_string(l) + ",127.0.0.1:" + std::to_string(p);
  }
  /// Waits for an event of the port up to 1 s.
  bool Next(tpp_can* c, tpp_can_event* e) {
    for (int i = 0; i < 100; i++) {
      if (tpp_can_next(c, e) == 1) {
        return true;
      }
      (void)tpp_can_wait(c, tpp_can_now_ms(c) + 10);
    }
    return false;
  }
  tpp_can a, b;
};

TEST(CanUdpPort, FramesBothWaysAndTheSentEventAtTheWrite) {
  Pair p;
  EXPECT_EQ(tpp_can_caps(&p.a), TPP_CAN_CAP_FD | TPP_CAN_CAP_FIFO);
  const tpp_can_frame f = Frame(0x100, 0, {1, 2, 3, 4, 5, 6, 7, 8});
  ASSERT_EQ(tpp_can_write(&p.a, &f, 77), 0);
  tpp_can_event e;
  ASSERT_EQ(tpp_can_next(&p.a, &e), 1) << "the SENT event is there at once";
  EXPECT_EQ(e.kind, static_cast<std::uint32_t>(TPP_CAN_EV_SENT));
  EXPECT_EQ(e.tag, 77u);
  EXPECT_EQ(e.ok, 1u);
  ASSERT_TRUE(p.Next(&p.b, &e));
  EXPECT_EQ(e.kind, static_cast<std::uint32_t>(TPP_CAN_EV_FRAME));
  EXPECT_EQ(e.frame.id, 0x100u);
  EXPECT_EQ(Bytes(e.frame.data, e.frame.data + e.frame.len),
            (Bytes{1, 2, 3, 4, 5, 6, 7, 8}));
  const tpp_can_frame g = Frame(0x1ABCDEF, 3, Bytes(64, 0xC3));
  ASSERT_EQ(tpp_can_write(&p.b, &g, 1), 0);
  ASSERT_TRUE(p.Next(&p.a, &e));
  EXPECT_EQ(e.frame.id, 0x1ABCDEFu);
  EXPECT_EQ(e.frame.flags, 3u);
  EXPECT_EQ(e.frame.len, 64u);
  EXPECT_EQ(tpp_can_next(&p.a, &e), 0);
}

TEST(CanUdpPort, AFrameThatTheFormatLacksIsUnsupported) {
  Pair p;
  const tpp_can_frame f = Frame(0x100, 0, Bytes(12, 1));  // 12 bytes without FD
  EXPECT_EQ(tpp_can_write(&p.a, &f, 1), TPP_LINK_E_UNSUPPORTED);
  tpp_can_event e;
  EXPECT_EQ(tpp_can_next(&p.a, &e), 0) << "no SENT event for a frame that was refused";
}

// A datagram that is no frame is dropped without a word: the next one that is a frame
// comes through, and nothing is reported for the others.
TEST(CanUdpPort, ADatagramThatIsNoFrameIsDropped) {
  Pair p;
  const std::uint8_t junk[] = {1, 2, 3};
  ASSERT_EQ(send(tpp_can_udp_fd(&p.a), junk, sizeof junk, 0), 3);
  const tpp_can_frame f = Frame(0x101, 0, {9});
  ASSERT_EQ(tpp_can_write(&p.a, &f, 5), 0);
  tpp_can_event e;
  ASSERT_TRUE(p.Next(&p.b, &e));
  EXPECT_EQ(e.kind, static_cast<std::uint32_t>(TPP_CAN_EV_FRAME));
  EXPECT_EQ(e.frame.id, 0x101u);
  EXPECT_EQ(tpp_can_next(&p.b, &e), 0);
}

// A node alone: the datagram goes where nobody listens; the write is accepted and the
// SENT event is there, and later calls are not troubled by the refusal that the system
// reports.
TEST(CanUdpPort, ANodeAloneSendsIntoTheVoid) {
  tpp_can c;
  ASSERT_EQ(tpp_can_open(&c, "127.0.0.1:0,127.0.0.1:9"), 0);
  const tpp_can_frame f = Frame(0x100, 0, {1});
  for (std::uint32_t i = 0; i < 20; i++) {
    ASSERT_EQ(tpp_can_write(&c, &f, i), 0) << i;
    tpp_can_event e;
    ASSERT_EQ(tpp_can_next(&c, &e), 1);
    EXPECT_EQ(e.tag, i);
  }
  tpp_can_event e;
  EXPECT_EQ(tpp_can_next(&c, &e), 0);
  tpp_can_close(&c);
}

TEST(CanUdpPort, TheNameAndTheLifeOfAPort) {
  tpp_can c;
  EXPECT_EQ(tpp_can_open(&c, "10.0.0.1:5,127.0.0.1:6"), TPP_LINK_E_INVALID_ARGUMENT)
      << "only 127.0.0.1";
  EXPECT_EQ(tpp_can_open(&c, "127.0.0.1:5"), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_can_open(&c, "127.0.0.1:x,127.0.0.1:6"), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_can_open(&c, "127.0.0.1:0,127.0.0.1:70000"), TPP_LINK_E_INVALID_ARGUMENT);
  EXPECT_EQ(tpp_can_open(&c, nullptr), TPP_LINK_E_INVALID_ARGUMENT);
  tpp_can closed = {};
  EXPECT_EQ(tpp_can_udp_fd(&closed), -1);
  EXPECT_EQ(tpp_can_caps(&closed), 0u);
  EXPECT_EQ(tpp_can_recover(&closed), TPP_LINK_E_BAD_STATE);
  ASSERT_EQ(tpp_can_open(&c, "127.0.0.1:0,127.0.0.1:9"), 0);
  EXPECT_GE(tpp_can_udp_fd(&c), 0);
  EXPECT_EQ(tpp_can_recover(&c), TPP_LINK_E_BAD_STATE);
  EXPECT_EQ(tpp_can_abort(&c), 0);
  tpp_can_close(&c);
  tpp_can_close(&c);
  EXPECT_EQ(tpp_can_udp_fd(&c), -1);
  EXPECT_EQ(tpp_can_write(&c, &(const tpp_can_frame&)Frame(0x100, 0, {1}), 1),
            TPP_LINK_E_IO);
}

// The wait ends early with a datagram and at the time without one.
TEST(CanUdpPort, WaitEndsWithADatagramOrTheTime) {
  Pair p;
  const std::uint64_t t0 = tpp_can_now_ms(&p.b);
  ASSERT_EQ(tpp_can_wait(&p.b, t0 + 60), 0);
  EXPECT_GE(tpp_can_now_ms(&p.b) - t0, 40u);
  ASSERT_EQ(tpp_can_write(&p.a, &(const tpp_can_frame&)Frame(0x100, 0, {1}), 1), 0);
  const std::uint64_t t1 = tpp_can_now_ms(&p.b);
  ASSERT_EQ(tpp_can_wait(&p.b, t1 + 5000), 0);
  EXPECT_LT(tpp_can_now_ms(&p.b) - t1, 1000u);
}

}  // namespace
