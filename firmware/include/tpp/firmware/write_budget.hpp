// write_budget.hpp: how often settings may be written to the flash. A flash wears out with each write, and a host could write for ever. So there is an allowance: some
// writes at once, for a person who sets up a new device, and then one more a minute. What is left is noted in the retained block, so a restart gives nothing back.
#ifndef TPP_FIRMWARE_WRITE_BUDGET_HPP_
#define TPP_FIRMWARE_WRITE_BUDGET_HPP_

#include <cstdint>
#include <type_traits>

#include "tpp/firmware/pin_memory.hpp"

namespace tpp::fw {

inline constexpr std::uint32_t kWritesAtOnce = 16;       ///< The most writes that can be saved up.
inline constexpr std::uint32_t kWriteEveryMs = 60'000;  ///< The time after which one more write is allowed.

/// The note as the retained block holds it.
struct RetainedWrites {
  std::uint32_t left = 0;   ///< The writes that are left, 0 to kWritesAtOnce.
  std::uint32_t check = 0;  ///< The check value of the word before it.
};
static_assert(std::has_unique_object_representations_v<RetainedWrites> && sizeof(RetainedWrites) == 8, "plain bytes, no padding");

/// Where the note starts in the retained block: behind the 64 bytes that every chip with such a block has.
inline constexpr std::uint32_t kWritesOffset = kPinsOffset + sizeof(RetainedPins);

/// The allowance of flash writes. A device starts with all of it after its power came on. After a restart it goes on with what was left. A chip whose retained block has
/// no room for the note (fewer than 72 bytes, or none) cannot know that: there a start starts with no writes, and gets one a minute, unless the power came on or the
/// reset pin was pulled, which no host can do.
class WriteBudget {
 public:
  /// The time now, in milliseconds since the start: gives back a write for each kWriteEveryMs that has passed. Without this call the allowance only shrinks.
  void clock(std::uint64_t now);
  /// Takes count writes, before they are done. False when fewer are left: then none is taken.
  bool take(std::uint32_t count);

 private:
  /// Reads the note, once.
  void load();
  /// Writes the note, if the chip has room for it.
  void store() const;
  std::uint64_t now_ = 0;    ///< The last time that is known.
  std::uint64_t since_ = 0;  ///< When the wait for the next write began.
  std::uint32_t left_ = 0;   ///< The writes that are left.
  bool read_ = false;        ///< The note was read.
  bool timed_ = false;       ///< The time is known.
};

}  // namespace tpp::fw

#endif  // TPP_FIRMWARE_WRITE_BUDGET_HPP_
