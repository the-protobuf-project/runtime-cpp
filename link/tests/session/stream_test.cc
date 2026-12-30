// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/session/stream_test.cc The stream binding (spec.md section 4.4):
 * deframing in any chunking, frame limits, the extra 00, and the in-place framing of sent
 * units. @ingroup link_tests */
#include <algorithm>
#include <cstdint>
#include <cstring>

#include "gtest/gtest.h"
#include "link/tests/session/rig.h"
#include "tpp/link/core/io/schedule/scheduler.h"
#include "tpp/link/core/state.h"

namespace {

using tpp_test::Bytes;
using tpp_test::Frame;
using tpp_test::Hello;
using tpp_test::Rig;
using tpp_test::WithCrc;

constexpr std::uint32_t kMine = 0x11223344U;
constexpr std::uint32_t kPeer = 0xA1B2C3D4U;

/// The frame of the peer's HELLO, echoing nonce echo.
Bytes PeerHello(std::uint32_t echo = 0) {
  return Frame(WithCrc(Hello(kPeer, echo), 0, 0));
}

/// A rig on a stream transport (unit 24), up, with its first HELLO taken.
struct Stream : Rig {
  Stream() : Rig(tpp_test::kStream, 24) {
    Up(kMine);
    EXPECT_EQ(Take(), Frame(WithCrc(Hello(kMine, 0), 0, 0), true))
        << "the first frame after up has the extra 00";
  }
  void Feed(const Bytes& b, std::size_t chunk) {
    for (std::size_t i = 0; i < b.size(); i += chunk) {
      const std::size_t n = i + chunk < b.size() ? chunk : b.size() - i;
      ASSERT_EQ(tpp_link_receive(l(), b.data() + i, static_cast<std::uint32_t>(n), now),
                TPP_LINK_OK);
    }
  }
};

TEST(StreamTx, ExtraZeroOnTheFirstFrameAndAfter100MsIdle) {
  Stream r;
  r.now += 50;
  r.Feed(PeerHello(), 100);
  EXPECT_EQ(r.Take(), Frame(WithCrc(Hello(kMine, kPeer), 0, 0)))
      << "50 ms after the last frame: none";
  r.now += 99;
  r.Feed(PeerHello(), 100);
  EXPECT_EQ(r.Take(), Frame(WithCrc(Hello(kMine, kPeer), 0, 0))) << "99 ms";
  r.now += 100;
  r.Feed(PeerHello(), 100);
  EXPECT_EQ(r.Take(), Frame(WithCrc(Hello(kMine, kPeer), 0, 0), true))
      << "100 ms: the extra 00";
}

TEST(StreamRx, TheSameFrameInAnyChunking) {
  for (const std::size_t chunk : {1U, 2U, 3U, 7U, 100U}) {
    Stream r;
    r.Feed(PeerHello(), chunk);
    EXPECT_EQ(r.Take(), Frame(WithCrc(Hello(kMine, kPeer), 0, 0))) << chunk;
    EXPECT_COUNT(r, packets_in, 1U);
  }
}

TEST(StreamRx, TwoFramesInOneChunkAndEmptyFrames) {
  Stream r;
  Bytes b = PeerHello();
  const Bytes second = PeerHello(kMine);
  b.insert(b.end(), second.begin(), second.end());
  r.Feed(b, 1000);
  EXPECT_EQ(r.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_ESTABLISHED));
  EXPECT_COUNT(r, packets_in, 2U);
  r.Feed(Bytes{0x00, 0x00}, 1);
  EXPECT_COUNT(r, drop_empty_frame, 2U);
  EXPECT_COUNT(r, packets_in, 2U) << "an empty frame is not a packet";
}

TEST(StreamRx, AnExtraZeroInFrontIsAnEmptyFrame) {
  Stream r;
  Bytes b = {0x00};
  const Bytes f = PeerHello();
  b.insert(b.end(), f.begin(), f.end());
  r.Feed(b, 5);
  EXPECT_COUNT(r, drop_empty_frame, 1U);
  EXPECT_EQ(r.Take(), Frame(WithCrc(Hello(kMine, kPeer), 0, 0)));
}

TEST(StreamRx, BadCobsAndBadCrcFramesAreDroppedAndTheNextOneWorks) {
  Stream r;
  r.Feed(Bytes{0x05, 0x01, 0x02, 0x00}, 2);  // the code promises 4 bytes, 2 follow
  EXPECT_COUNT(r, drop_cobs, 1U);
  Bytes bad = WithCrc(Hello(kPeer, 0), 0, 0);
  bad[3] ^= 0x40;
  r.Feed(Frame(bad), 4);
  EXPECT_COUNT(r, drop_crc, 1U);
  EXPECT_TRUE(r.Take().empty());
  r.Feed(PeerHello(), 4);
  EXPECT_EQ(r.Take(), Frame(WithCrc(Hello(kMine, kPeer), 0, 0)));
}

TEST(StreamRx, ALostDelimiterJoinsTwoFramesIntoOneDrop) {
  Stream r;
  Bytes b = PeerHello();
  b.pop_back();
  const Bytes f = PeerHello();
  b.insert(b.end(), f.begin(), f.end());
  r.Feed(b, 9);
  EXPECT_COUNT(r, drop_crc, 1U);
  EXPECT_COUNT(r, drop_cobs, 0U);
  EXPECT_EQ(r.State(), static_cast<std::uint32_t>(TPP_LINK_STATE_HELLO));
  EXPECT_TRUE(r.Take().empty());
  r.Feed(PeerHello(), 9);
  EXPECT_EQ(r.Take(), Frame(WithCrc(Hello(kMine, kPeer), 0, 0)));
}

TEST(StreamRx, TheFrameLimitIsFmaxAndLongGarbageIsOneDrop) {
  TPP_SKIP_WITHOUT_COUNTERS();
  Stream r;
  Bytes h = Hello(kPeer, 0);
  h.resize(244, 0xEE);
  r.Feed(Frame(WithCrc(h, 0, 0)),
         50);  // 248 content bytes: a frame of 249, the most Fmax lets through
  EXPECT_COUNT(r, drop_frame_too_long, 0U);
  EXPECT_COUNT(r, drop_oversize, 0U);
  EXPECT_COUNT(r, packets_in, 1U);
  h.push_back(0xEE);
  r.Feed(Frame(WithCrc(h, 0, 0)), 50);
  EXPECT_COUNT(r, drop_frame_too_long, 1U);
  r.Feed(Bytes(3000, 0x7F), 64);
  r.Feed(Bytes{0x00}, 1);
  EXPECT_COUNT(r, drop_frame_too_long, 2U);
  r.Feed(PeerHello(), 64);
  EXPECT_COUNT(r, packets_in, 2U);
}

/// n bytes of a kind that is hard for COBS: all zero, all 0xFF, a ramp, or a zero at
/// every 254th byte.
Bytes Pattern(std::size_t n, int kind) {
  Bytes p(n);
  for (std::size_t i = 0; i < n; ++i) {
    p[i] = kind == 0   ? 0x00
           : kind == 1 ? 0xFF
           : kind == 2 ? static_cast<std::uint8_t>(i * 7 + 1)
                       : (i % 254 == 253 ? 0x00 : 0x55);
  }
  p[0] = static_cast<std::uint8_t>(kind == 3 ? 0x10 : 0x00);
  return p;
}

// The unit is built in the caller's buffer: the staged packet and the frame share it, and
// nothing is written beyond cap.
TEST(StreamTx, FramingInPlaceMatchesTheLibraryEncoderForEverySize) {
  Stream r;
  for (std::uint32_t cap : {24U, 60U, 255U, 257U, 300U, 520U}) {
    Bytes buf(cap + 16U, 0xA5);
    std::uint32_t room = 0;
    std::uint8_t* stage = tpp_link_sched_stage(r.l(), buf.data(), cap, &room);
    ASSERT_NE(stage, nullptr);
    for (std::uint32_t n = 1; n <= room; ++n) {
      for (int kind = 0; kind < 4; ++kind) {
        const Bytes p = Pattern(n, kind);
        std::fill(buf.begin(), buf.end(), static_cast<std::uint8_t>(0xA5));
        std::memcpy(stage, p.data(), n);
        r.now += 100;  // every frame is 100 ms after the last: the extra 00 each time
        ASSERT_EQ(tpp_link_tick(r.l(), r.now), TPP_LINK_OK);
        std::uint32_t len = 0;
        ASSERT_EQ(tpp_link_sched_frame(r.l(), stage, n, buf.data(), cap, &len),
                  TPP_LINK_OK);
        const Bytes want = Frame(WithCrc(p, kind == 3 ? kMine : 0U, 0U), true);
        ASSERT_LE(len, cap) << cap << " " << n;
        ASSERT_EQ(Bytes(buf.begin(), buf.begin() + len), want)
            << "cap " << cap << " n " << n << " kind " << kind;
        for (std::uint32_t i = cap; i < cap + 16U; ++i) {
          ASSERT_EQ(buf[i], 0xA5) << "wrote past cap";
        }
      }
    }
    const std::uint32_t one_more =
        room + 1U + 4U;  // content bytes of a packet of room + 1
    EXPECT_GT(one_more + (one_more + 253U) / 254U + 2U, cap)
        << "the room is the largest that fits";
  }
}

TEST(StreamTx, APacketLargerThanTheRoomIsRefused) {
  Stream r;
  Bytes buf(100);
  std::uint32_t room = 0;
  ASSERT_NE(tpp_link_sched_stage(r.l(), buf.data(), 100, &room), nullptr);
  const Bytes p(room + 1U, 0x33);
  std::uint32_t len = 7;
  EXPECT_EQ(tpp_link_sched_frame(r.l(), p.data(), room + 1U, buf.data(), 100, &len),
            TPP_LINK_E_BUFFER_TOO_SMALL);
  EXPECT_EQ(len, 0U);
  EXPECT_EQ(tpp_link_sched_stage(r.l(), buf.data(), 5, &room), nullptr);
}

}  // namespace
