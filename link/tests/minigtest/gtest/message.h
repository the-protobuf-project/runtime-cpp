// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/minigtest/gtest/message.h The text a test streams after an assertion:
 * ASSERT_EQ(a, b) << "why" << value. @ingroup link_tests */
#ifndef TPP_TESTS_MINIGTEST_GTEST_MESSAGE_H_
#define TPP_TESTS_MINIGTEST_GTEST_MESSAGE_H_

#include <ostream>
#include <sstream>
#include <string>

namespace testing {

/// Collects what is streamed into it, as googletest's Message does; a value is written as
/// an ostream writes it.
class Message {
 public:
  /// An empty message.
  Message() = default;
  /// Appends value and returns the message.
  template <class T> Message& operator<<(const T& value) {
    text_ << value;
    return *this;
  }
  /// Appends an ostream manipulator such as std::endl and returns the message.
  Message& operator<<(std::ostream& (*manipulator)(std::ostream&)) {
    text_ << manipulator;
    return *this;
  }
  /// The text so far.
  std::string str() const {
    return text_.str();
  }

 private:
  /// The text.
  std::ostringstream text_;
};

}  // namespace testing

#endif  // TPP_TESTS_MINIGTEST_GTEST_MESSAGE_H_
