// Plain test for the CMake build, which carries no googletest dependency.
#include <cstdint>

#include "placeholder/placeholder.hpp"

int main() {
  if (tpp::placeholder::Add(2U, 3U) != 5U) {
    return 1;
  }
  if (tpp::placeholder::Add(UINT32_MAX, 2U) != 1U) {
    return 1;
  }
  return 0;
}
