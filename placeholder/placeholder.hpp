/**
 * @file placeholder.hpp
 * Placeholder C++ wrapper over the C function; delete it with the rest of the
 * placeholder directory once real code exists.
 */
#ifndef TPP_PLACEHOLDER_PLACEHOLDER_HPP_
#define TPP_PLACEHOLDER_PLACEHOLDER_HPP_

#include <cstdint>

#include "placeholder/placeholder.h"

namespace tpp {
namespace placeholder {

/** Returns a + b, wrapping around on overflow. */
inline std::uint32_t Add(std::uint32_t a, std::uint32_t b) noexcept {
  return placeholder_add(a, b);
}

}  // namespace placeholder
}  // namespace tpp

#endif  // TPP_PLACEHOLDER_PLACEHOLDER_HPP_
