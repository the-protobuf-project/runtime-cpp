// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/cpp/api/size_test.cc Static checks: the header compiles and works
 * with -fno-exceptions -fno-rtti, and sizeof(Link<Limits>) is the documented formula.
 * @ingroup link_tests */
#if defined(__cpp_exceptions) || defined(__cpp_rtti) || defined(__GXX_RTTI) || \
    defined(__EXCEPTIONS)
#error "this test must be built with -fno-exceptions -fno-rtti"
#endif

#include <cstdio>

#include "link/tests/cpp/rig/rig.hpp"
#include "link/tests/support/features.h"
#include "link/tests/cpp/rig/thermo_codec.hpp"

namespace tpp_test {
namespace {

constexpr Limits kSmall{.max_packet = 64,
                        .mtu = 24,
                        .channels = 2,
                        .max_message = 100,
                        .rx_slots = 1,
                        .tx_slots = 1,
                        .max_calls = 1,
                        .handlers = 3};
/// The parked replies: three entries (the limit is cut to max_calls: 9 asked, 4 given) of
/// a payload that is the encode buffer, which is smaller than a message.
constexpr Limits kPark{.max_packet = 64,
                       .mtu = 24,
                       .channels = 2,
                       .max_message = 100,
                       .rx_slots = 1,
                       .tx_slots = 1,
                       .max_calls = 4,
                       .handlers = 3,
                       .scratch = 50,
                       .parked = 9};
/// The same with no parked reply.
constexpr Limits kNone{.max_packet = 64,
                       .mtu = 24,
                       .channels = 2,
                       .max_message = 100,
                       .rx_slots = 1,
                       .tx_slots = 1,
                       .max_calls = 4,
                       .handlers = 3,
                       .scratch = 50,
                       .parked = 0};
constexpr Limits kStream{.max_packet = 244,
                         .mtu = 20,
                         .channels = 3,
                         .max_message = 256,
                         .rx_slots = 2,
                         .tx_slots = 2,
                         .max_calls = 2,
                         .handlers = 2,
                         .stream = true,
                         .scratch = 64};

static_assert(!std::is_copy_constructible_v<Link<kSmall>> &&
              !std::is_move_constructible_v<Link<kSmall>>);
static_assert(!std::is_copy_assignable_v<Link<kSmall>> &&
              !std::is_move_assignable_v<Link<kSmall>>);
static_assert(sizeof(Link<kSmall>) == link_bytes(kSmall) &&
              Link<kSmall>::kBytes == link_bytes(kSmall));
static_assert(sizeof(Link<kLimits>) == link_bytes(kLimits) &&
              sizeof(Link<kStream>) == link_bytes(kStream));
static_assert(sizeof(Link<kPark>) == link_bytes(kPark) &&
              sizeof(Link<kNone>) == link_bytes(kNone));
static_assert(kPark.park_count() == 4 && kNone.park_count() == 0 &&
              kSmall.park_count() == 1 && Limits{}.parked == 1 &&
              !Limits{.parked = 256}.valid());
static_assert(park_bytes(kPark) == 50 && park_bytes(kSmall) == 100 &&
              park_bytes(Limits{.max_message = 40, .scratch = 60}) ==
                  40);  // the smaller of scratch and max_message
static_assert(sizeof(ParkSlot<50>) == park_slot_bytes(kPark) &&
              park_slot_bytes(kPark) == 64 &&
              park_slot_bytes(kSmall) == 112);  // 12 bytes and the payload, to 4
static_assert(sizeof(ParkEntry) == 12);
static_assert(Status::Ok == Status() &&
              Status::WouldBlock == Status(Status::WouldBlock) &&
              !(Status::Busy == Status::Ok));
static_assert(Status::from_c(TPP_LINK_E_NO_CODEC) == Status::NoCodec &&
              Status::Busy == Status::from_c(TPP_LINK_E_BUSY));
static_assert(!Limits{.channels = 17}.valid() && !Limits{.max_message = 0}.valid() &&
              Limits{}.valid());
static_assert(sizeof(Closure) == kClosureBytes && alignof(Closure) == alignof(void*));

/// A captured pointer, four of them, and five.
struct Four {
  void* a[4];
  void operator()(const Event&) const {}
};
/// Too many captures.
struct Five {
  void* a[5];
  void operator()(const Event&) const {}
};
/// A callable that is not trivially copyable.
struct Heavy {
  Heavy(const Heavy&) {}
  void operator()(const Event&) const {}
};
static_assert(Storable<Four> && !Storable<Five> && !Storable<Heavy> &&
              Storable<void (*)(const Event&)>);
static_assert(Encodable<Reading> && Decodable<Interval> && HasCodec<Blob> &&
              !Encodable<int> && !Decodable<int>);
static_assert(Transport<Port> && ConnectionAware<Port>);

/// The state block the C core sizes for lim and the facts, as a config.
std::uint32_t CoreStateSize(const Limits& lim, bool stream, bool crc = false) {
  const std::uint8_t codecs[1] = {TPP_LINK_CODEC_PROTOBUF};
  tpp_link_config c = {};
  c.struct_size = sizeof c;
  c.abi_version = TPP_LINK_ABI_VERSION;
  c.codecs = codecs;
  c.codecs_len = 1;
  c.transport_flags = (stream ? 0U : TPP_LINK_T_BOUNDARIES) |
                      (crc ? 0U : TPP_LINK_T_INTEGRITY) | TPP_LINK_T_ORDERED |
                      TPP_LINK_T_RELIABLE;
  c.max_packet = lim.max_packet;
  c.mtu = lim.mtu;
  c.channels = lim.channels;
  c.max_message = lim.max_message;
  c.rx_slots = lim.rx_slots;
  c.tx_slots = lim.tx_slots;
  c.max_calls = lim.max_calls;
  return tpp_link_state_size(&c);
}

TEST(Size, TheStateBlockIsTheSizeTheCoreWants) {
  TPP_SKIP_WITHOUT_STREAM();
  EXPECT_EQ(state_bytes(kSmall), CoreStateSize(kSmall, false));
  EXPECT_EQ(state_bytes(kLimits), CoreStateSize(kLimits, false));
  EXPECT_EQ(
      state_bytes(kStream),
      CoreStateSize(kStream, true,
                    true));  // a stream that needs the CRC trailer: Fmax(max_packet + 4)
  EXPECT_GE(state_bytes(kStream),
            CoreStateSize(kStream, true, false));  // one that does not needs less
}

TEST(Size, SizeofLinkIsTheDocumentedFormula) {
  const auto r8 = [](std::size_t n) { return (n + 7) / 8 * 8; };
  const Limits& l = kSmall;
  const std::size_t formula =
      r8(r8(sizeof(LinkBase)) + r8(CoreStateSize(l, false)) + l.handlers * sizeof(Entry) +
         (l.max_calls + l.tx_slots) * sizeof(Pending) +
         stream_slots(l) * sizeof(StreamSlot) +
         l.park_count() * (std::size_t{12} + (std::size_t{l.max_message} + 3) / 4 * 4) +
         l.max_message /* scratch */ + (l.max_packet + 4) /* rx */ + l.mtu /* tx */);
  EXPECT_EQ(sizeof(Link<kSmall>), formula);
  std::printf(
      "sizeof(Link<kSmall>) = %zu (LinkBase %zu, state %u, Entry %zu, Pending %zu)\n",
      sizeof(Link<kSmall>), sizeof(LinkBase), CoreStateSize(l, false), sizeof(Entry),
      sizeof(Pending));
}

TEST(Size, EachParkedReplyCostsItsHeaderAndPayload) {
  const auto r8 = [](std::size_t n) { return (n + 7) / 8 * 8; };
  const Limits& l = kPark;
  const std::size_t base =
      r8(r8(sizeof(LinkBase)) + r8(CoreStateSize(l, false)) + l.handlers * sizeof(Entry) +
         (l.max_calls + l.tx_slots) * sizeof(Pending) +
         stream_slots(l) * sizeof(StreamSlot) + 50 /* scratch */ +
         (l.max_packet + 4) /* rx */ + l.mtu /* tx */);
  EXPECT_EQ(sizeof(Link<kNone>), base);  // no entry, no byte
  EXPECT_EQ(sizeof(Link<kPark>),
            r8(base + std::size_t{4} * 64));  // four entries of 12 + 50 rounded up to 4
  std::printf("Link<kPark> %zu bytes, Link<kNone> %zu: %zu for each entry\n",
              sizeof(Link<kPark>), sizeof(Link<kNone>), park_slot_bytes(kPark));
}

TEST(Size, EveryLinkOfTheseLimitsInitialises) {
  TPP_SKIP_WITHOUT_STREAM();
  Wire w;
  const Port p0(w, 0), p1(w, 1, 20, true);
  const Link<kSmall> small(
      MakeConfig(),
      Facts{.mtu = 24, .boundaries = true, .integrity = true, .ordered = true});
  const Link<kLimits> big(MakeConfig(), p0.facts());
  const Link<kStream> stream(MakeConfig(), p1.facts());
  EXPECT_TRUE(small.ok() && big.ok() && stream.ok());
  const Link<kStream> datagram(
      MakeConfig(), p0.facts());  // a stream reservation also serves a datagram binding
  EXPECT_TRUE(datagram.ok());
}

// A bug of the C core, found by this layer and fixed: the arrays of the state block were
// not aligned when channels is odd on a 64-bit target (sizeof(tpp_link_channel) is 28, so
// off_rx and everything after it was 4 modulo 8, and tpp_link_call_out wants 8). api.md
// section 1.2 itself uses channels = 3. Run with --config=ubsan: "misaligned address ...
// tpp_link_call_out" is no longer reported.
TEST(CoreBugs, OddChannelCountKeepsTheCallTableAligned) {
  TPP_SKIP_WITHOUT_CALLS();
  constexpr Limits odd{.max_packet = 244,
                       .mtu = 20,
                       .channels = 3,
                       .max_message = 256,
                       .rx_slots = 1,
                       .tx_slots = 1,
                       .max_calls = 2,
                       .handlers = 2};
  Pair<odd> p;
  ASSERT_TRUE(p.Open());
  constexpr Method<Blob, Blob> m{.id = 32, .channel = 1};
  const Result<Call> c = p.a.call(m, Blob{}, 100, [](const Outcome<Blob>&) {}, p.now);
  EXPECT_TRUE(c);
}

TEST(Size, NoExceptionsAndNoRttiHere) {
#if defined(__cpp_exceptions) || defined(__cpp_rtti)
  EXPECT_TRUE(false);
#else
  EXPECT_TRUE(true);  // the #error at the top of the file is the check; this keeps the
                      // claim in the test list
#endif
}

}  // namespace
}  // namespace tpp_test
