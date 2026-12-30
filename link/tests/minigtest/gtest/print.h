// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/minigtest/gtest/print.h How a value is shown in the text of a failed
 * assertion: numbers, strings in quotes, enums as numbers, ranges in braces.
 * @ingroup link_tests */
#ifndef TPP_TESTS_MINIGTEST_GTEST_PRINT_H_
#define TPP_TESTS_MINIGTEST_GTEST_PRINT_H_

#include <cstddef>
#include <iterator>
#include <ostream>
#include <sstream>
#include <string>
#include <string_view>
#include <type_traits>

namespace testing {
namespace internal {

/// True when a value can be written to an ostream.
template <class T>
concept Streamable = requires(std::ostream& os, const T& value) { os << value; };

/// True for a type with begin and end, such as std::vector.
template <class T>
concept Range = requires(const T& value) {
  std::begin(value);
  std::end(value);
};

/// The largest number of elements of a range that is shown.
constexpr std::size_t kMaxShown = 32;

/// Writes value to os in the form that a failure text uses.
template <class T> void PrintValue(std::ostream& os, const T& value) {
  using D = std::remove_cv_t<T>;
  if constexpr (std::is_same_v<D, bool>) {
    os << (value ? "true" : "false");
  } else if constexpr (std::is_same_v<D, char> || std::is_same_v<D, signed char> ||
                       std::is_same_v<D, unsigned char>) {
    os << static_cast<int>(value);
  } else if constexpr (std::is_function_v<T>) {
    os << "function";
  } else if constexpr (std::is_enum_v<D>) {
    PrintValue(os, static_cast<std::underlying_type_t<D>>(value));
  } else if constexpr (std::is_same_v<D, std::nullptr_t>) {
    os << "nullptr";
  } else if constexpr (std::is_pointer_v<D> &&
                       std::is_same_v<std::remove_cv_t<std::remove_pointer_t<D>>, char>) {
    if (value == nullptr) {
      os << "NULL";
    } else {
      os << '"' << value << '"';
    }
  } else if constexpr (std::is_pointer_v<D> &&
                       std::is_function_v<std::remove_pointer_t<D>>) {
    os << "function pointer";
  } else if constexpr (std::is_pointer_v<D>) {
    os << static_cast<const volatile void*>(value);
  } else if constexpr (std::is_convertible_v<const D&, std::string_view>) {
    os << '"' << std::string_view(value) << '"';
  } else if constexpr (Streamable<D>) {
    os << value;
  } else if constexpr (Range<D>) {
    std::size_t n = 0;
    os << "{ ";
    for (const auto& element : value) {
      if (n != 0) {
        os << ", ";
      }
      if (n == kMaxShown) {
        os << "...";
        break;
      }
      PrintValue(os, element);
      ++n;
    }
    os << (n == 0 ? "}" : " }");
  } else {
    os << "<" << sizeof(D) << "-byte object>";
  }
}

/// The text PrintValue writes for value.
template <class T> std::string Show(const T& value) {
  std::ostringstream os;
  PrintValue(os, value);
  return os.str();
}

}  // namespace internal
}  // namespace testing

#endif  // TPP_TESTS_MINIGTEST_GTEST_PRINT_H_
