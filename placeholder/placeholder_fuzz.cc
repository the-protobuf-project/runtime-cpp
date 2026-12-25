#include <cstddef>
#include <cstdint>

#include "placeholder/placeholder.hpp"

// Sums the input bytes; the fuzzer only proves the engine is wired up.
extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data,
                                      std::size_t size) {
  std::uint32_t sum = 0;
  for (std::size_t i = 0; i < size; ++i) {
    sum = tpp::placeholder::Add(sum, data[i]);
  }
  return sum == 0xFFFFFFFFU ? 1 : 0;
}
