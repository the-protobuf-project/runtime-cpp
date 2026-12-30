// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/fuzz/common/examples.h
 * The worked examples of spec.md section 16 as hex text: the packets (X1 to X4 and X7)
 * and the serial frames on the wire (X1, X5). The standalone driver mutates them and
 * writes them as the seed corpus; they are test data, not a copy of the spec's vectors.
 * @ingroup link_fuzz */
#ifndef TPP_FUZZ_EXAMPLES_H_
#define TPP_FUZZ_EXAMPLES_H_

#include <vector>

namespace tpp_fuzz {

/** A named example: hex bytes. */
struct Example {
  const char* name; /**< file name stem of the seed corpus */
  const char* hex;  /**< bytes as hex text */
};

/** The packets of spec.md section 16: DATA, ACK and HELLO, whole and fragmented. */
const std::vector<Example>& PacketExamples();

/** The stream units of spec.md section 16 (X1, X5): a COBS frame and its 00 delimiter,
 * with and without the idle-gap 00. */
const std::vector<Example>& WireExamples();

}  // namespace tpp_fuzz

#endif  // TPP_FUZZ_EXAMPLES_H_
