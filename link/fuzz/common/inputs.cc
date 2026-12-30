// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/fuzz/common/inputs.cc Input generation of the standalone driver (see
 * inputs.h). @ingroup link_fuzz */
#include "link/fuzz/common/inputs.h"

#include <algorithm>
#include <utility>

#include "link/fuzz/common/examples.h"
#include "link/fuzz/reassembly/reassembly_seeds.h"
#include "link/fuzz/stream/stream_check.h"

namespace tpp_fuzz {
namespace {

constexpr std::size_t kMaxLen = 512;
constexpr std::uint8_t kInteresting[] = {0x00, 0x01, 0x02, 0x0F, 0x10, 0x11, 0x12,
                                         0x13, 0x20, 0x21, 0x7F, 0x80, 0xFE, 0xFF};
constexpr std::uint8_t kControls[] = {0x00, 0x01, 0x10, 0x11, 0x12, 0x13,
                                      0x20, 0x21, 0x30, 0x40, 0x80, 0xF0};

/// One of the bytes that often find bugs (0, 0x7F, 0x80, 0xFF and the like).
std::uint8_t Interesting(Rng& rng) {
  return kInteresting[rng.Below(sizeof kInteresting)];
}

/** The two bytes in front of a stream input: Fmax selector (the table half 249 of the
 * time), then chunk seed and mode. */
Bytes StreamHeader(Rng& rng) {
  const std::uint8_t fmax =
      rng.Below(3) == 0 ? rng.Byte() : static_cast<std::uint8_t>(0x80u | rng.Below(16));
  return {fmax, rng.Byte()};
}

}  // namespace

/// The seed inputs of target, each with its name.
std::vector<std::pair<std::string, Bytes>> SeedCorpus(Target target) {
  std::vector<std::pair<std::string, Bytes>> out;
  if (target == Target::kReassembly) {
    return ReassemblySeeds();
  }
  if (target == Target::kPacket) {
    for (const Example& e : PacketExamples()) {
      out.emplace_back(e.name, FromHex(e.hex));
    }
    return out;
  }
  const std::uint8_t fmax249 =
      0x86;  // table entry 6: Fmax 249, max_packet 244 with the CRC (section 4.4)
  for (const Example& e : WireExamples()) {
    Bytes in = {fmax249, 0x01};
    const Bytes wire = FromHex(e.hex);
    in.insert(in.end(), wire.begin(), wire.end());
    out.emplace_back(e.name, in);
  }
  for (const Example& e :
       PacketExamples()) {  // structured: the packet is a piece, the target frames it
    const Bytes packet = FromHex(e.hex);
    Bytes in = {fmax249, kStructured | 0x01u, static_cast<std::uint8_t>(packet.size())};
    in.insert(in.end(), packet.begin(), packet.end());
    out.emplace_back(std::string(e.name) + "_piece", in);
  }
  return out;
}

/// A random input for target, up to 300 bytes.
Bytes RandomInput(Rng& rng, Target target) {
  Bytes in = target == Target::kStream ? StreamHeader(rng) : Bytes();
  const std::size_t n = rng.Below(301);
  const std::uint32_t kind = rng.Below(4);
  if (target == Target::kPacket && kind == 3 && n > 0) {
    in.push_back(kControls[rng.Below(sizeof kControls)]);
  }
  while (in.size() < n) {
    switch (kind) {
      case 0:
        in.push_back(rng.Byte());
        break;
      case 1:
        in.push_back(Interesting(rng));
        break;
      case 2:
        in.push_back(rng.Below(8) == 0 ? rng.Byte() : 0);
        break;
      default:
        in.push_back(rng.Byte() | (rng.Below(3) == 0 ? 0x80u : 0u));
        break;
    }
  }
  return in;
}

/// One input of corpus with one to four random edits.
Bytes Mutate(Rng& rng, const std::vector<Bytes>& corpus) {
  Bytes in = corpus[rng.Below(static_cast<std::uint32_t>(corpus.size()))];
  for (std::uint32_t edits = 1 + rng.Below(4); edits > 0; --edits) {
    const std::uint32_t at =
        in.empty() ? 0 : rng.Below(static_cast<std::uint32_t>(in.size()));
    const auto pos = in.begin() + static_cast<std::ptrdiff_t>(at);
    switch (in.empty() ? 3 : rng.Below(9)) {
      case 0:
        in[at] = static_cast<std::uint8_t>(in[at] ^ (1u << rng.Below(8)));
        break;
      case 1:
        in[at] = rng.Byte();
        break;
      case 2:
        in[at] = Interesting(rng);
        break;
      case 3:
        in.insert(pos, rng.Below(2) == 0 ? rng.Byte() : Interesting(rng));
        break;
      case 4:
        in.erase(pos);
        break;
      case 5:
        in.resize(at);
        break;
      case 6: {  // a copy of up to 16 bytes, next to the original
        const Bytes slice(pos, pos + static_cast<std::ptrdiff_t>(std::min<std::size_t>(
                                         rng.Below(16), in.size() - at)));
        in.insert(pos, slice.begin(), slice.end());
        break;
      }
      case 7:
        std::swap(in[at], in[rng.Below(static_cast<std::uint32_t>(in.size()))]);
        break;
      default: {
        const Bytes& other = corpus[rng.Below(static_cast<std::uint32_t>(
            corpus.size()))];  // splice: head of in, tail of other
        const auto from = static_cast<std::ptrdiff_t>(
            rng.Below(static_cast<std::uint32_t>(other.size()) + 1u));
        in.resize(at);
        in.insert(in.end(), other.begin() + from, other.end());
      }
    }
    if (in.size() > kMaxLen) {
      in.resize(kMaxLen);
    }
  }
  return in;
}

}  // namespace tpp_fuzz
