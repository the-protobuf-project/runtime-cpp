// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/ctl/src/feed.cpp feed.cpp: the clock of the client, and the items of a
 * request stream: the one of the command line, or a line of standard input for each.
 * @ingroup fw_ctl */
#include "feed.hpp"

#include <chrono>

#include "tpp/ctl/message.hpp"

namespace tpp::ctl {
namespace {
/// The clock of the client: one that only goes forward.
using Clock = std::chrono::steady_clock;
}  // namespace

std::uint64_t Now() {
  return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(
                                        Clock::now().time_since_epoch())
                                        .count());
}

std::string Feed::Step(const Flight& flight) {
  if (closed_ || flight.done) {
    return "";
  }
  std::string line, error;
  if (!waiting_ && !one_ && lines_.Next(line)) {
    ++number_;
    words_.clear();
    if (!Split(line, words_)) {
      return "line " + std::to_string(number_) + ": a quote is not closed";
    }
    waiting_ = true;
  }
  if (waiting_) {
    const Memory item = ReadFields(row_, words_, error);
    if (!error.empty()) {
      return (one_ ? "" : "line " + std::to_string(number_) + ": ") + error;
    }
    const link::Status sent = flight.send(item.data(), Now());
    if (sent == link::Status::WouldBlock) {
      return "";
    }
    waiting_ = false;
    if (!sent) {
      return "an item could not be sent (is it too long?)";
    }
  } else if (one_ || lines_.ended()) {
    closed_ = flight.end(Now()).ok();
  }
  return "";
}

}  // namespace tpp::ctl
