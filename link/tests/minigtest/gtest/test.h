// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/minigtest/gtest/test.h Test, TEST and TEST_F, the list of registered
 * tests and the runner that main calls. @ingroup link_tests */
#ifndef TPP_TESTS_MINIGTEST_GTEST_TEST_H_
#define TPP_TESTS_MINIGTEST_GTEST_TEST_H_

#include <cstdio>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "gtest/report.h"

namespace testing {

/// The base of every test: SetUp, then TestBody, then TearDown. A fixture derives from it
/// and TEST_F bodies derive from the fixture.
class Test {
 public:
  /// Lets a test be deleted through the base.
  virtual ~Test() = default;
  /// Runs SetUp, the body (unless SetUp failed or skipped) and TearDown.
  void Run() {
    SetUp();
    if (internal::Current().failures == 0 && !internal::Current().skipped) {
      TestBody();
    }
    TearDown();
  }
  /// True when a check of the running test has failed.
  static bool HasFailure() {
    return internal::Current().failures != 0;
  }
  /// True when the running test skipped itself.
  static bool IsSkipped() {
    return internal::Current().skipped;
  }

 protected:
  /// Prepares the fixture; empty by default.
  virtual void SetUp() {}
  /// Cleans up the fixture; empty by default.
  virtual void TearDown() {}
  /// The body of the test.
  virtual void TestBody() = 0;
};

namespace internal {

/// Makes a test object.
using Factory = std::function<std::unique_ptr<Test>()>;

/// One registered test: its name as Suite.Name and the way to make it.
struct Case {
  /// The full name.
  std::string name;
  /// Makes the test object.
  Factory make;
};

/// Every registered test, in order of registration.
inline std::vector<Case>& Cases() {
  static std::vector<Case> cases;
  return cases;
}

/// Work to do before the first test runs: the TEST_P tests are turned into one test per
/// parameter.
inline std::vector<std::function<void()>>& Expanders() {
  static std::vector<std::function<void()>> expanders;
  return expanders;
}

/// Registers a test at start-up.
struct Registrar {
  /// Adds the test suite.name made by make.
  Registrar(const char* suite, const char* name, Factory make) {
    Cases().push_back({std::string(suite) + "." + name, std::move(make)});
  }
};

/// Runs every registered test and prints the result of each and a summary. The exit
/// status of main: 0 when nothing failed.
inline int RunAll() {
  for (const auto& expand : Expanders()) {
    expand();
  }
  Expanders().clear();
  int passed = 0;
  std::vector<std::string> failed, skipped;
  for (const Case& c : Cases()) {
    Current() = Outcome();
    std::printf("[ RUN      ] %s\n", c.name.c_str());
    c.make()->Run();
    const Outcome& o = Current();
    const char* mark = o.failures != 0 ? "[  FAILED  ]"
                       : o.skipped     ? "[  SKIPPED ]"
                                       : "[       OK ]";
    std::printf("%s %s\n", mark, c.name.c_str());
    if (o.failures != 0) {
      failed.push_back(c.name);
    } else if (o.skipped) {
      skipped.push_back(c.name);
    } else {
      ++passed;
    }
  }
  std::printf("[==========] %zu tests ran: %d passed, %zu skipped, %zu failed\n",
              Cases().size(), passed, skipped.size(), failed.size());
  for (const std::string& name : failed) {
    std::printf("[  FAILED  ] %s\n", name.c_str());
  }
  return failed.empty() ? 0 : 1;
}

}  // namespace internal

/// Accepts the command line as googletest's does; the stand-in has no options.
inline void InitGoogleTest(int*, char**) {}

}  // namespace testing

/// Defines and registers a test whose body derives from base; the body follows.
// clang-format off
#define TPP_MG_TEST(suite, name, base) class suite##_##name##_Test : public base { public: void TestBody() override; }; static ::testing::internal::Registrar suite##_##name##_registrar(#suite, #name, [] { return std::unique_ptr<::testing::Test>(new suite##_##name##_Test); }); void suite##_##name##_Test::TestBody()
// clang-format on
/// Defines and registers one test; the body follows.
#define TEST(suite, name) TPP_MG_TEST(suite, name, ::testing::Test)
/// Defines and registers one test of the fixture class; the body follows.
#define TEST_F(fixture, name) TPP_MG_TEST(fixture, name, fixture)

#endif  // TPP_TESTS_MINIGTEST_GTEST_TEST_H_
