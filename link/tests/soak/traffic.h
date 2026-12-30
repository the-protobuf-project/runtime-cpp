// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/soak/traffic.h The traffic of a run: a schedule drawn from the seed
 * (the first N items are the same whatever N is, so a failure can be cut down by lowering
 * --messages) and the per-channel queues that hold an item until its send call accepts
 * it. @ingroup link_tests */
#ifndef TPP_HOST_SOAK_TRAFFIC_H_
#define TPP_HOST_SOAK_TRAFFIC_H_

#include <cstdint>
#include <deque>
#include <string>
#include <utility>
#include <vector>

#include "link/tests/soak/node.h"

namespace tpp_soak {

/// One message to start: when, from which node, on which channel, of what kind and size.
struct Item {
  /// Virtual time it becomes due.
  std::uint64_t t;
  /// Sender (0 = A, 1 = B) and channel (1..kChannels).
  std::uint32_t node, chan;
  /// Kind and payload size.
  Kind kind;
  /// Payload bytes.
  std::uint32_t len;
};

/// Draws count items starting at start_ms: bursts (half of the gaps are 0) and quiet
/// moments (1..20 ms), 40 per cent acknowledged publishes, 30 best effort, 30 calls;
/// sizes 1..16, 17..60 or 61..kMaxMessage.
inline std::vector<Item> MakeSchedule(std::uint64_t seed, std::uint32_t count,
                                      std::uint64_t start_ms, bool calls = true) {
  Rng r(seed ^ 0x7A11CULL);
  std::vector<Item> v;
  std::uint64_t t = start_ms;
  for (std::uint32_t i = 0; i < count; ++i) {
    Item it;
    t += r.Below(2) == 0U ? 0U : 1U + r.Below(20);
    it.t = t;
    it.node = r.Below(2);
    it.chan = 1U + r.Below(kChannels);
    const std::uint32_t k = r.Below(10);
    it.kind =
        k < 4U ? Kind::kAck : (k < 7U ? Kind::kBe : (calls ? Kind::kCall : Kind::kAck));
    const std::uint32_t c = r.Below(100);
    it.len = c < 25U ? 1U + r.Below(16)
                     : (c < 60U ? 17U + r.Below(44) : 61U + r.Below(kMaxMessage - 60U));
    v.push_back(it);
  }
  return v;
}

/// Releases items at their time and offers them to the nodes, one queue per node and
/// channel (head of line: an item waits until the one before it was accepted).
class Traffic {
 public:
  /// Takes the schedule.
  explicit Traffic(std::vector<Item> items) : items_(std::move(items)) {}
  /// Offers what is due; returns the number of items accepted now. Calls are skipped (and
  /// counted) when the core says UNSUPPORTED.
  std::uint32_t Pump(Node* nodes[2], Ledger& ledger, std::uint64_t now) {
    std::uint32_t sent = 0;
    for (; next_ < items_.size() && items_[next_].t <= now; ++next_) {
      q_[items_[next_].node][items_[next_].chan - 1U].push_back(items_[next_]);
    }
    for (std::uint32_t n = 0; n < 2U; ++n) {
      for (std::uint32_t c = 0; c < kChannels; ++c) {
        std::deque<Item>& q = q_[n][c];
        while (!q.empty()) {
          const Item& it = q.front();
          const std::int32_t rc = nodes[n]->Send(it.chan, it.kind, it.len, now);
          last_rc_[n][c] = rc;
          if (rc == TPP_LINK_E_WOULD_BLOCK || rc == TPP_LINK_E_NOT_OPEN) {
            break;
          }
          if (rc == TPP_LINK_OK) {
            ++sent;
          } else if (rc == TPP_LINK_E_UNSUPPORTED && it.kind == Kind::kCall) {
            ++skipped_calls;
          } else {
            ledger.Fail("send refused with %d: node %u, channel %u, kind %d, %u bytes",
                        rc, it.node, it.chan, static_cast<int>(it.kind), it.len);
          }
          q.pop_front();
        }
      }
    }
    return sent;
  }
  /// Time of the next item not released yet, or UINT64_MAX.
  std::uint64_t NextTime() const {
    return next_ < items_.size() ? items_[next_].t : UINT64_MAX;
  }
  /// True when every item was released and accepted (or skipped).
  bool Done() const {
    if (next_ < items_.size()) {
      return false;
    }
    for (const auto& row : q_) {
      for (const auto& q : row) {
        if (!q.empty()) {
          return false;
        }
      }
    }
    return true;
  }
  /// "A ch1: 3 waiting (last result -1)" for every non-empty queue: where the traffic is
  /// stuck.
  std::string Describe() const {
    std::string s;
    for (std::uint32_t n = 0; n < 2U; ++n) {
      for (std::uint32_t c = 0; c < kChannels; ++c) {
        if (!q_[n][c].empty()) {
          s += (n == 0U ? " A" : " B") + std::string(" ch") + std::to_string(c + 1U) +
               ": " + std::to_string(q_[n][c].size()) + " waiting, last send result " +
               std::to_string(last_rc_[n][c]) + ";";
        }
      }
    }
    return s;
  }
  /// Time of the last item.
  std::uint64_t EndTime() const {
    return items_.empty() ? 0U : items_.back().t;
  }
  /// Calls dropped because the core answered UNSUPPORTED.
  std::uint32_t skipped_calls = 0;

 private:
  /// The schedule.
  std::vector<Item> items_;
  /// The next item to release.
  std::size_t next_ = 0;
  /// The last result of a send call by node and channel.
  std::int32_t last_rc_[2][kChannels] = {};
  /// Released items by node and channel.
  std::deque<Item> q_[2][kChannels];
};

}  // namespace tpp_soak

#endif  // TPP_HOST_SOAK_TRAFFIC_H_
