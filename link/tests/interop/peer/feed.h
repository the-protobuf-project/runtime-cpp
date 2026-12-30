// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/interop/peer/feed.h The traffic of a run as a queue per node and
 * channel: an item waits until the send call accepts it (head of line), as in
 * link/tests/soak/traffic.h, but the send is a function of the caller (a command to a
 * peer process), not a method of the soak's Node. @ingroup link_tests */
#ifndef TPP_HOST_INTEROP_FEED_H_
#define TPP_HOST_INTEROP_FEED_H_

#include <cstdint>
#include <deque>
#include <string>
#include <vector>

#include "link/tests/soak/traffic.h"

namespace tpp_interop {

/// Releases the items of a schedule at their time and offers them to a send function.
class Feed {
 public:
  /// Takes the items of node (0 = A, 1 = B; -1 = both). skip, when given, holds for each
  /// channel the number of items of that node already started by an earlier incarnation
  /// of the peer (they are left out).
  Feed(const std::vector<tpp_soak::Item>& items, int node,
       const std::uint32_t* skip = nullptr) {
    std::uint32_t seen[2][tpp_soak::kChannels] = {};
    for (const tpp_soak::Item& it : items) {
      if (node >= 0 && static_cast<int>(it.node) != node) {
        continue;
      }
      const std::uint32_t k = seen[it.node][it.chan - 1U]++;
      if (skip != nullptr && k < skip[it.chan - 1U]) {
        continue;
      }
      items_.push_back(it);
    }
  }
  /// Offers what is due at now to send(item), which returns the link's result code.
  /// WOULD_BLOCK and NOT_OPEN keep the item (and what is behind it on its channel)
  /// waiting; a call answered UNSUPPORTED is skipped and counted; any other refusal is
  /// kept in error() and the item is dropped. Returns the number of items accepted now.
  template <class Send> std::uint32_t Pump(std::uint64_t now, Send&& send) {
    std::uint32_t sent = 0;
    for (; next_ < items_.size() && items_[next_].t <= now; ++next_) {
      q_[items_[next_].node][items_[next_].chan - 1U].push_back(items_[next_]);
    }
    for (std::uint32_t n = 0; n < 2U; ++n) {
      for (std::uint32_t c = 0; c < tpp_soak::kChannels; ++c) {
        std::deque<tpp_soak::Item>& q = q_[n][c];
        while (!q.empty()) {
          const tpp_soak::Item it = q.front();
          const std::int32_t rc = send(it);
          last_rc_[n][c] = rc;
          if (rc == TPP_LINK_E_WOULD_BLOCK || rc == TPP_LINK_E_NOT_OPEN) {
            break;
          }
          if (rc == TPP_LINK_OK) {
            ++sent;
          } else if (rc == TPP_LINK_E_UNSUPPORTED && it.kind == tpp_soak::Kind::kCall) {
            ++skipped_calls;
          } else if (error.empty()) {
            error = "send refused with " + std::to_string(rc) + ": node " +
                    std::to_string(n) + ", channel " + std::to_string(it.chan);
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
  /// Time of the last item (0 when there is none).
  std::uint64_t EndTime() const {
    return items_.empty() ? 0U : items_.back().t;
  }
  /// Where the traffic is stuck: "A ch1: 3 waiting (last result -1);" for every non-empty
  /// queue.
  std::string Describe() const {
    std::string s;
    for (std::uint32_t n = 0; n < 2U; ++n) {
      for (std::uint32_t c = 0; c < tpp_soak::kChannels; ++c) {
        if (!q_[n][c].empty()) {
          s += std::string(n == 0U ? " A" : " B") + " ch" + std::to_string(c + 1U) +
               ": " + std::to_string(q_[n][c].size()) + " waiting, last send result " +
               std::to_string(last_rc_[n][c]) + ";";
        }
      }
    }
    return s;
  }
  /// Calls dropped because the core answered UNSUPPORTED.
  std::uint32_t skipped_calls = 0;
  /// The first refusal that is neither a wait nor a skip (empty when none).
  std::string error;

 private:
  /// The items taken, in time order.
  std::vector<tpp_soak::Item> items_;
  /// The next item to release.
  std::size_t next_ = 0;
  /// The last result of a send by node and channel.
  std::int32_t last_rc_[2][tpp_soak::kChannels] = {};
  /// Released items by node and channel.
  std::deque<tpp_soak::Item> q_[2][tpp_soak::kChannels];
};

}  // namespace tpp_interop

#endif  // TPP_HOST_INTEROP_FEED_H_
