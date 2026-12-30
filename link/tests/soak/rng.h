// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/soak/rng.h Deterministic numbers and payloads of the soak: one
 * generator, and message bodies that carry their own counter so that the receiver can
 * name the message and check every byte without any state shared with the sender.
 * @ingroup link_tests */
#ifndef TPP_HOST_SOAK_RNG_H_
#define TPP_HOST_SOAK_RNG_H_

#include <cstddef>
#include <cstdint>

namespace tpp_soak {

/// The first id of the table; the id of a message is kFirstId + the low byte of its
/// counter.
constexpr std::uint32_t kFirstId = 32;
/// Names in the table of both sides (ids kFirstId .. kFirstId + kNames - 1).
constexpr std::uint32_t kNames = 256;
/// Application channels used (1..kChannels); the link has kChannels + 1 channels.
constexpr std::uint32_t kChannels = 3;
/// Largest payload of any message, and the max_message of both links.
constexpr std::uint32_t kMaxMessage = 200;

/// splitmix64 finalizer: mixes x into 64 well spread bits.
inline std::uint64_t Mix(std::uint64_t x) {
  x += 0x9E3779B97F4A7C15ULL;
  x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ULL;
  x = (x ^ (x >> 27)) * 0x94D049BB133111EBULL;
  return x ^ (x >> 31);
}

/// A seeded generator; the same seed gives the same numbers on every platform.
class Rng {
 public:
  /// Starts the stream of a seed.
  explicit Rng(std::uint64_t seed) : s_(Mix(seed)) {}
  /// The next 64 bits.
  std::uint64_t Next() {
    return Mix(s_ += 0x9E3779B97F4A7C15ULL);
  }
  /// A value in 0..n-1 (n > 0).
  std::uint32_t Below(std::uint32_t n) {
    return static_cast<std::uint32_t>(Next() >> 33) % n;
  }

 private:
  /// The state.
  std::uint64_t s_;
};

/// The stream of a message: direction (0 = A to B, 1 = B to A), channel 1..kChannels,
/// best effort or acknowledged (a call is acknowledged).
inline std::uint32_t Key(std::uint32_t dir, std::uint32_t chan, bool best_effort) {
  return (dir * kChannels + (chan - 1U)) * 2U + (best_effort ? 1U : 0U);
}

/// Streams of a run.
constexpr std::uint32_t kStreams = 2U * kChannels * 2U;

/// Writes the payload of message `counter` of stream `key`: byte 0 is the counter's high
/// byte (the low byte is in the id), the rest a pseudo-random body fixed by (seed, key,
/// counter), so the receiver can regenerate and compare it.
inline void FillPayload(std::uint64_t seed, std::uint32_t key, std::uint32_t counter,
                        std::uint32_t len, std::uint8_t* out) {
  std::uint64_t h = Mix(seed ^ Mix((static_cast<std::uint64_t>(key) << 32) | counter));
  out[0] = static_cast<std::uint8_t>(counter >> 8);
  for (std::uint32_t i = 1; i < len; ++i) {
    if (((i - 1U) & 7U) == 0U) {
      h = Mix(h);
    }
    out[i] = static_cast<std::uint8_t>(h >> (8U * ((i - 1U) & 7U)));
  }
}

/// The length of the reply to request `counter` of stream `key`: 1..kMaxMessage, fixed by
/// the same numbers on both sides.
inline std::uint32_t ReplyLen(std::uint64_t seed, std::uint32_t key,
                              std::uint32_t counter) {
  return 1U + static_cast<std::uint32_t>(
                  Mix(seed ^ Mix(0xABCDEFULL + (static_cast<std::uint64_t>(key) << 32) +
                                 counter)) %
                  kMaxMessage);
}

/// The stream number that marks the body of a reply to a request of stream `key`
/// (distinct from every request stream).
inline std::uint32_t ReplyKey(std::uint32_t key) {
  return key + 0x100U;
}

}  // namespace tpp_soak

#endif  // TPP_HOST_SOAK_RNG_H_
