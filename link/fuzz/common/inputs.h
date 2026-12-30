// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/fuzz/common/inputs.h
 * Input generation of the standalone driver: a seeded generator, random inputs of length
 * 0..300, mutations of the examples of spec.md section 16, and the seed corpus of each
 * target (as bytes, and as files).
 * @ingroup link_fuzz */
#ifndef TPP_FUZZ_INPUTS_H_
#define TPP_FUZZ_INPUTS_H_

#include <cstdint>
#include <string>
#include <vector>

#include "link/fuzz/common/fuzz_util.h"

namespace tpp_fuzz {

/** xorshift64*: the same sequence on every host, so a seed replays. */
class Rng {
 public:
  /** Starts the sequence at seed (0 is replaced by 1). */
  explicit Rng(std::uint64_t seed) : s_(seed != 0 ? seed : 1u) {}
  /** The next 64 bits. */
  std::uint64_t Next() {
    s_ ^= s_ >> 12;
    s_ ^= s_ << 25;
    s_ ^= s_ >> 27;
    return s_ * 0x2545F4914F6CDD1DULL;
  }
  /** A value in 0..n-1 (n > 0). */
  std::uint32_t Below(std::uint32_t n) {
    return static_cast<std::uint32_t>((Next() >> 32) % n);
  }
  /** A byte. */
  std::uint8_t Byte() {
    return static_cast<std::uint8_t>(Next() >> 40);
  }

 private:
  /** The state of the generator (never 0). */
  std::uint64_t s_;
};

/** The three targets of this directory: the packet decoder, the stream frame decoder and
 * the message reassembly. */
enum class Target {
  kPacket,
  kStream,
  kReassembly
};

/** The seed corpus of a target as (file name, bytes): the examples, as the target reads
 * them (the stream target gets its 2-byte header). */
std::vector<std::pair<std::string, Bytes>> SeedCorpus(Target target);

/** An input of 0..300 bytes: uniform, from a small alphabet, mostly zero, or a plausible
 * control byte and random bytes. */
Bytes RandomInput(Rng& rng, Target target);

/** One to four random edits (flip, set, insert, delete, truncate, duplicate, swap,
 * splice) of a corpus entry; at most 512 bytes. */
Bytes Mutate(Rng& rng, const std::vector<Bytes>& corpus);

}  // namespace tpp_fuzz

#endif  // TPP_FUZZ_INPUTS_H_
