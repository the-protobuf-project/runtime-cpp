// A small stand-in for the parts of googletest that the tests use, so that the CMake build runs them with no
// dependency. Bazel builds use the real googletest. Supports TEST, EXPECT_*/ASSERT_* (EQ, NE, LT, LE, GT, GE, TRUE, FALSE)
// ; the failing expression is printed, values are not. No "<< message".
#ifndef TPP_TESTS_MINIGTEST_GTEST_GTEST_H_
#define TPP_TESTS_MINIGTEST_GTEST_GTEST_H_

#include <cstdio>

namespace testing {
namespace internal {

struct Case {
  const char* suite;
  const char* name;
  void (*run)();
  Case* next;
};

inline Case*& Head() {
  static Case* head = nullptr;
  return head;
}

inline int& Failures() {
  static int failures = 0;
  return failures;
}

struct Registrar {
  explicit Registrar(Case* c) {
    c->next = Head();
    Head() = c;
  }
};

inline void Fail(const char* file, int line, const char* expr) {
  std::fprintf(stderr, "%s:%d: failure: %s\n", file, line, expr);
  ++Failures();
}

inline int RunAll() {
  int run = 0;
  for (Case* c = Head(); c != nullptr; c = c->next) {
    const int before = Failures();
    c->run();
    std::printf("[%s] %s.%s\n", Failures() == before ? " OK " : "FAIL", c->suite, c->name);
    ++run;
  }
  std::printf("%d tests, %d failures\n", run, Failures());
  return Failures() == 0 ? 0 : 1;
}

}  // namespace internal
}  // namespace testing

#define TPP_MG_CHECK(cond, text, ret) \
  if (cond) {                         \
  } else                              \
    ret ::testing::internal::Fail(__FILE__, __LINE__, text)

#define EXPECT_TRUE(c) TPP_MG_CHECK(static_cast<bool>(c), "EXPECT_TRUE(" #c ")", )
#define EXPECT_FALSE(c) TPP_MG_CHECK(!static_cast<bool>(c), "EXPECT_FALSE(" #c ")", )
#define EXPECT_EQ(a, b) TPP_MG_CHECK((a) == (b), "EXPECT_EQ(" #a ", " #b ")", )
#define EXPECT_NE(a, b) TPP_MG_CHECK((a) != (b), "EXPECT_NE(" #a ", " #b ")", )
#define EXPECT_LT(a, b) TPP_MG_CHECK((a) < (b), "EXPECT_LT(" #a ", " #b ")", )
#define EXPECT_LE(a, b) TPP_MG_CHECK((a) <= (b), "EXPECT_LE(" #a ", " #b ")", )
#define EXPECT_GT(a, b) TPP_MG_CHECK((a) > (b), "EXPECT_GT(" #a ", " #b ")", )
#define EXPECT_GE(a, b) TPP_MG_CHECK((a) >= (b), "EXPECT_GE(" #a ", " #b ")", )
#define ASSERT_TRUE(c) TPP_MG_CHECK(static_cast<bool>(c), "ASSERT_TRUE(" #c ")", return)
#define ASSERT_EQ(a, b) TPP_MG_CHECK((a) == (b), "ASSERT_EQ(" #a ", " #b ")", return)
#define ASSERT_NE(a, b) TPP_MG_CHECK((a) != (b), "ASSERT_NE(" #a ", " #b ")", return)

#define TEST(suite, name)                                                                        \
  static void suite##_##name##_body();                                                           \
  static ::testing::internal::Case suite##_##name##_case = {#suite, #name, &suite##_##name##_body, nullptr}; \
  static ::testing::internal::Registrar suite##_##name##_reg(&suite##_##name##_case);            \
  static void suite##_##name##_body()

#endif  // TPP_TESTS_MINIGTEST_GTEST_GTEST_H_
