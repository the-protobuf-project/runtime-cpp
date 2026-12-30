// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/minigtest/gtest/param.h Value-parameterised tests: TestWithParam,
 * TEST_P, INSTANTIATE_TEST_SUITE_P and Values. @ingroup link_tests */
#ifndef TPP_TESTS_MINIGTEST_GTEST_PARAM_H_
#define TPP_TESTS_MINIGTEST_GTEST_PARAM_H_

#include <memory>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "gtest/test.h"

namespace testing {

/// The base of a fixture that runs once per parameter; the parameter of the running test
/// is GetParam().
template <class T> class TestWithParam : public Test {
 public:
  /// The type of the parameter.
  using ParamType = T;
  /// The parameter of the running test.
  static const T& GetParam() {
    return *Slot();
  }
  /// Where the runner puts the parameter before it makes the test; not for tests.
  static const T*& Slot() {
    static const T* slot = nullptr;
    return slot;
  }
};

/// The parameters given to Values: they are converted to the parameter type of the
/// fixture.
template <class... Ts> class ValueArray {
 public:
  /// Keeps the values.
  explicit ValueArray(Ts... values) : values_(std::move(values)...) {}
  /// The values as a vector of T.
  template <class T> std::vector<T> ToVector() const {
    return std::apply(
        [](const auto&... v) { return std::vector<T>{static_cast<T>(v)...}; }, values_);
  }

 private:
  /// The values.
  std::tuple<Ts...> values_;
};

/// The parameters of an INSTANTIATE_TEST_SUITE_P: one test per value.
template <class... Ts> ValueArray<Ts...> Values(Ts... values) {
  return ValueArray<Ts...>(std::move(values)...);
}

namespace internal {

/// The TEST_P tests of one fixture: a name and a way to make the test, in order of
/// definition.
template <class Fixture> std::vector<std::pair<std::string, Factory>>& Patterns() {
  static std::vector<std::pair<std::string, Factory>> patterns;
  return patterns;
}

/// Registers a TEST_P test of the fixture at start-up.
template <class Fixture> struct PatternRegistrar {
  /// Adds the test name made by make.
  PatternRegistrar(const char* name, Factory make) {
    Patterns<Fixture>().emplace_back(name, std::move(make));
  }
};

/// An INSTANTIATE_TEST_SUITE_P: when the runner starts, every TEST_P test of the fixture
/// is added once per parameter.
template <class Fixture> struct Instantiation {
  /// Records that the tests of suite are to run with the values of gen, named
  /// prefix/suite.name/index.
  template <class Generator>
  Instantiation(const char* prefix, const char* suite, const Generator& gen) {
    auto params = std::make_shared<std::vector<typename Fixture::ParamType>>(
        gen.template ToVector<typename Fixture::ParamType>());
    const std::string head = std::string(prefix) + "/" + suite + ".";
    Expanders().push_back([params, head] {
      for (const auto& pattern : Patterns<Fixture>()) {
        for (std::size_t i = 0; i < params->size(); ++i) {
          Factory make = pattern.second;
          Cases().push_back(
              {head + pattern.first + "/" + std::to_string(i), [params, i, make] {
                 Fixture::Slot() = &(*params)[i];
                 return make();
               }});
        }
      }
    });
  }
};

}  // namespace internal
}  // namespace testing

/// Defines one test of the parameterised fixture; the body follows.
// clang-format off
#define TEST_P(suite, name) class suite##_##name##_Test : public suite { public: void TestBody() override; }; static ::testing::internal::PatternRegistrar<suite> suite##_##name##_pattern(#name, [] { return std::unique_ptr<::testing::Test>(new suite##_##name##_Test); }); void suite##_##name##_Test::TestBody()
// clang-format on
/// Runs the TEST_P tests of suite with the parameters of the generator that follows
/// (Values(...)).
// clang-format off
#define INSTANTIATE_TEST_SUITE_P(prefix, suite, ...) static ::testing::internal::Instantiation<suite> tpp_mg_##prefix##_##suite##_instantiation(#prefix, #suite, __VA_ARGS__)
// clang-format on

#endif  // TPP_TESTS_MINIGTEST_GTEST_PARAM_H_
