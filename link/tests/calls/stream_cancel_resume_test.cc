// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/calls/stream_cancel_resume_test.cc The C core alone (two tpp_link
 * objects), a streaming call cancelled while its ITEM is in flight, then the next work on
 * the same channel (spec.md 6.7, 7.4, 7.7). The core is right and the numbers are the
 * contract that the typed layer and the applications above it rely on: the item of the
 * cancelled call still reaches the callee's on_item (it was in flight), the CANCEL
 * follows its ACK, and then consume of that call is NOT_FOUND ("no such call", rule 2 of
 * 7.7), so an application that keeps counting the item gets INVALID_ARGUMENT for the next
 * call (it counts more than that call delivered), no GRANT goes out, and the sender stops
 * at the window. Dropping the count when the call is over lets the next call run.
 * @ingroup link_tests */
#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

#include "gtest/gtest.h"
#include "link/tests/support/features.h"
#include "tpp/link.h"

namespace tpp_test {
namespace {

using Unit = std::vector<std::uint8_t>;  ///< One packet.

/// One end: a link with a window of 2, the items it was given, its events, and its latest
/// results.
struct End {
  char name;                          ///< Its letter in the trace.
  tpp_link* link = nullptr;           ///< The link.
  std::vector<std::uint64_t> mem;     ///< Its memory.
  tpp_link_config cfg{};              ///< Its configuration.
  std::vector<std::uint32_t> items;   ///< The call of each item delivered, in order.
  std::vector<std::uint32_t> events;  ///< The codes of the events, in order.
  int done = 0;                       ///< Results of calls and publishes reported.
  /// Records the item and takes it as delivered (not consumed).
  static std::int32_t OnItem(void* u, const tpp_link_item* it) {
    return static_cast<End*>(u)->items.push_back(it->call_id), TPP_LINK_OK;
  }
  /// Keeps the request: the call stays open, unanswered.
  static std::int32_t OnRequest(void*, const tpp_link_request*) {
    return TPP_LINK_OK;
  }
  /// Records the event.
  static void OnEvent(void* u, const tpp_link_event* e) {
    static_cast<End*>(u)->events.push_back(e->code);
  }
  /// Counts the result.
  static void OnResult(void* u, const tpp_link_result*) {
    ++static_cast<End*>(u)->done;
  }
  /// How many events of this code.
  int Count(std::uint32_t code) const {
    return static_cast<int>(std::count(events.begin(), events.end(), code));
  }
  /// Builds the link; check link != nullptr.
  explicit End(char n) : name(n) {
    static const std::uint32_t kDigests[4] = {0x00000000U, 0x09E263A3U, 0x38EFEE64U,
                                              0x14BBBE7FU};
    static const std::uint8_t kCodec[1] = {TPP_LINK_CODEC_PROTOBUF};
    cfg.struct_size = sizeof(cfg), cfg.abi_version = TPP_LINK_ABI_VERSION,
    cfg.codecs = kCodec, cfg.codecs_len = 1, cfg.stream_window = 2;
    cfg.transport_flags = TPP_LINK_T_BOUNDARIES | TPP_LINK_T_INTEGRITY |
                          TPP_LINK_T_ORDERED | TPP_LINK_T_RELIABLE;
    cfg.max_packet = 244, cfg.mtu = 244, cfg.names_count = 3,
    cfg.names_digest = kDigests[3], cfg.names_prefix_digests = kDigests,
    cfg.schema_digest = 0xBCA9AFE5U;
    cfg.user = this, cfg.on_request = &OnRequest, cfg.on_item = &OnItem,
    cfg.on_event = &OnEvent;
    mem.assign((tpp_link_state_size(&cfg) + 7U) / 8U + 1U, 0U);
    if (tpp_link_init(mem.data(), tpp_link_state_size(&cfg), &cfg, &link) !=
        TPP_LINK_OK) {
      link = nullptr;
    }
  }
  /// Releases the link.
  ~End() {
    (void)tpp_link_deinit(link);
  }
  End(const End&) = delete;             ///< Not copyable.
  End& operator=(const End&) = delete;  ///< Not assignable.
};

/// Two ends and a wire that records every unit as "A> hex" or "B> hex" (the first bytes
/// only: control, channel and kind, seq).
struct Pair {
  End a{'A'}, b{'B'};              ///< The caller and the callee.
  std::uint64_t now = 1000;        ///< The clock.
  std::vector<std::string> trace;  ///< Every unit that moved, in order.
  /// Takes one unit of src, records it, and gives it to dst unless hold is set; the unit
  /// when held; empty when src had none.
  Unit Move(End& src, End& dst, bool hold = false) {
    Unit u(300);
    std::uint32_t n = 0;
    if (tpp_link_poll_send(src.link, u.data(), static_cast<std::uint32_t>(u.size()), &n,
                           now) != TPP_LINK_OK ||
        n == 0) {
      return {};
    }
    u.resize(n);
    std::string s = std::string(1, src.name) + ">";
    for (std::size_t i = 0; i < u.size() && i < 6; ++i) {
      s += " " + std::string(1, "0123456789ABCDEF"[u[i] >> 4]) +
           "0123456789ABCDEF"[u[i] & 15];
    }
    trace.push_back(s + (hold ? "  (held back)" : ""));
    if (!hold) {
      (void)tpp_link_receive(dst.link, u.data(), n, now);
    }
    return u;
  }
  /// Moves units both ways until none is left at the current time.
  void Settle() {
    while (!Move(a, b).empty() || !Move(b, a).empty()) {}
  }
  /// Runs ms milliseconds with the timers.
  void Run(std::uint32_t ms) {
    for (std::uint32_t i = 0; i < ms; ++i) {
      ++now, (void)tpp_link_tick(a.link, now), (void)tpp_link_tick(b.link, now), Settle();
    }
  }
};

/// A call of id 32 on channel 1; its call id in *id.
std::int32_t Call(Pair& p, std::uint32_t* id) {
  static const std::uint8_t kNone[1] = {0};
  tpp_link_call_args c{};
  c.struct_size = sizeof(c), c.abi_version = TPP_LINK_ABI_VERSION, c.user = &p.a,
  c.on_result = &End::OnResult, c.channel = 1, c.id = 32, c.deadline_ms = 60000;
  c.payload = kNone, c.payload_len = 0;
  return tpp_link_call(p.a.link, &c, id, p.now);
}

/// An ITEM of one byte on call id.
std::int32_t Item(Pair const& p, std::uint32_t id) {
  static const std::uint8_t kByte[1] = {0x08};
  return tpp_link_send_item(p.a.link, id, kByte, 1, p.now);
}

TEST(CoreCancelResume, ACancelledCallsKeptItemCannotBeConsumedAndTheNextCallIsNotHeldUp) {
  TPP_SKIP_WITHOUT_STREAMING();
  Pair p;
  ASSERT_TRUE(p.a.link != nullptr && p.b.link != nullptr);
  (void)tpp_link_transport_up(p.a.link, 0x11223344U, p.now),
      (void)tpp_link_transport_up(p.b.link, 0xD4C3B2A1U, p.now);
  p.Run(50);
  ASSERT_TRUE(tpp_link_get_state(p.a.link) == TPP_LINK_STATE_OPEN &&
              tpp_link_get_state(p.b.link) == TPP_LINK_STATE_OPEN);
  p.trace.clear();
  std::uint32_t one = 0, two = 0;
  ASSERT_EQ(Call(p, &one), TPP_LINK_OK);
  p.Settle();
  ASSERT_EQ(Item(p, one), TPP_LINK_OK);
  const Unit held = p.Move(p.a, p.b, true);  // the ITEM has left A and not reached B
  ASSERT_FALSE(held.empty());
  EXPECT_EQ(tpp_link_cancel(p.a.link, one, p.now), TPP_LINK_OK);
  EXPECT_EQ(Call(p, &two), TPP_LINK_E_WOULD_BLOCK)
      << "the CANCEL waits behind the item and holds the position (7.4)";
  (void)tpp_link_receive(p.b.link, held.data(), static_cast<std::uint32_t>(held.size()),
                         p.now);
  p.Settle();  // B takes the item (kept), ACKs it; A sends the CANCEL; B frees the call
  ASSERT_EQ(p.b.items.size(), 1U);
  EXPECT_EQ(p.b.Count(TPP_LINK_EV_CALL_CANCELLED), 1);
  EXPECT_EQ(tpp_link_consume(p.b.link, TPP_LINK_SIDE_CALLEE, one, 1, p.now),
            TPP_LINK_E_NOT_FOUND)
      << "7.7 rule 2: not open at the callee";
  EXPECT_EQ(p.a.Count(TPP_LINK_EV_CAN_SEND), 1)
      << "6.7: the position came free when the CANCEL was acknowledged";
  ASSERT_EQ(Call(p, &two), TPP_LINK_OK);
  p.Settle();
  EXPECT_EQ(Item(p, two), TPP_LINK_OK);
  p.Settle();
  EXPECT_EQ(Item(p, two), TPP_LINK_OK);
  p.Settle();
  EXPECT_EQ(Item(p, two), TPP_LINK_E_WOULD_BLOCK) << "the window of 2";
  EXPECT_EQ(tpp_link_consume(p.b.link, TPP_LINK_SIDE_CALLEE, two, 3, p.now),
            TPP_LINK_E_INVALID_ARGUMENT)
      << "the stale item counted: 3 of 2";
  p.Run(300);
  EXPECT_EQ(Item(p, two), TPP_LINK_E_WOULD_BLOCK)
      << "no GRANT, however long the loop runs";
  EXPECT_EQ(tpp_link_consume(p.b.link, TPP_LINK_SIDE_CALLEE, two, 2, p.now), TPP_LINK_OK)
      << "the count without the stale item";
  p.Settle();
  EXPECT_EQ(Item(p, two), TPP_LINK_OK);
}

}  // namespace
}  // namespace tpp_test
