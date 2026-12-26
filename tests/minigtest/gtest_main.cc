// main() for the CMake build without googletest.
#include "gtest/gtest.h"

int main() {
  return testing::internal::RunAll();
}
