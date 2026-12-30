// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/ctl/src/feed.hpp feed.hpp: the clock of the client and the items of a
 * request stream, which run.cpp sends. Not for a program that uses the client.
 * @ingroup fw_ctl */
#ifndef TPP_CTL_SRC_FEED_HPP_
#define TPP_CTL_SRC_FEED_HPP_

#include <unistd.h>

#include <cstdint>
#include <string>
#include <vector>

#include "tpp/ctl/flight.hpp"
#include "words.hpp"

namespace tpp::ctl {

/// Milliseconds on a clock that only goes forward. @return the time now
std::uint64_t Now();

/// Sends the items of a request stream: the one of the command line, or a line of
/// standard input for each.
class Feed {
 public:
  /// The items of a wish. @param wish the command line, read
  explicit Feed(const Wish& wish)
      : row_(wish.method->request),
        words_(wish.fields),
        one_(!wish.fields.empty()),
        waiting_(one_) {}
  /// Does what can be done now. Returns "" or why the call must end. @param flight the
  /// call @return "", or why the call must end
  std::string Step(const Flight& flight);

 private:
  const MessageRow& row_;           ///< What an item is.
  std::vector<std::string> words_;  ///< The words of the item that waits.
  bool one_;                        ///< The item is on the command line.
  bool waiting_;                    ///< An item waits to be sent.
  bool closed_ = false;             ///< The end is sent.
  int number_ = 0;                  ///< The number of the line.
  Lines lines_{STDIN_FILENO};       ///< The other items.
};

}  // namespace tpp::ctl

#endif  // TPP_CTL_SRC_FEED_HPP_
