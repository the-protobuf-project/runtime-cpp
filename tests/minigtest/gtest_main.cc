// main() for the CMake build without googletest.
#include "gtest/gtest.h"

int main(int argc, char** argv) {
  testing::InitGoogleTest(&argc, argv);
  return testing::internal::RunAll();
}
