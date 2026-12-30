// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/fuzz/common/examples.cc The worked examples of spec.md section 16 (see
 * examples.h). @ingroup link_fuzz */
#include "link/fuzz/common/examples.h"

namespace tpp_fuzz {

/// The packets of the examples of the specification, as hex.
const std::vector<Example>& PacketExamples() {
  static const std::vector<Example> kExamples = {
      {"x1_publish", "10 10 07 20 08 CC 21 10 90 1C"},
      {"x2_request", "12 21 00 21 01 00 88 27 08 D0 0F"},
      {"x2_final_ack", "20 20 00"},
      {"x2_reply", "12 22 00 01 00 00 08 D0 0F"},
      {"x3_hello_1", "00 11 44 33 22 11 00 00 00 00 F4 00 00 04 08 01 03 00"},
      {"x3_hello_2", "00 11 D4 C3 B2 A1 44 33 22 11 F4 00 00 01 04 01 03 00"},
      {"x3_hello_3", "01 11 44 33 22 11 D4 C3 B2 A1 F4 00 00 04 08 01 03 00"},
      {"x3_hello_4", "01 11 D4 C3 B2 A1 44 33 22 11 F4 00 00 01 04 01 03 00"},
      {"x3_setup", "12 00 00 01 06 03 00 7F BE BB 14 02 04 E5 AF A9 BC 03 01 01"},
      {"x3_final_ack", "20 00 00"},
      {"x4_frag_1", "13 30 00 00 28 23 00 01 02 03 04 05 06 07 08 09 0A 0B 0C 0D"},
      {"x4_frag_2", "13 30 00 0E 0E 0F 10 11 12 13 14 15 16 17 18 19 1A 1B 1C 1D"},
      {"x4_frag_3", "13 30 00 1E 1E 1F 20 21 22 23 24 25 26 27"},
      {"x4_final_ack", "20 30 00"},
      {"x4_progress_ack_1", "21 30 00 0E"},
      {"x4_progress_ack_2", "21 30 00 1E"},
      {"x7_frag_1", "13 00 00 00 12 01 06 03 00 7F BE BB 14 02 04 E5 AF A9 BC 03"},
      {"x7_frag_2", "13 00 00 0F 02 01 04"},
  };
  return kExamples;
}

/// The wire frames of the examples of the specification, as hex.
const std::vector<Example>& WireExamples() {
  static const std::vector<Example> kExamples = {
      {"x1_frame", "0F 10 10 07 20 08 CC 21 10 90 1C 21 D1 C6 21 00"},
      {"x1_frame_idle_gap", "00 0F 10 10 07 20 08 CC 21 10 90 1C 21 D1 C6 21 00"},
      {"x5_hello_frame",
       "01 06 11 44 33 22 11 01 01 01 02 F4 01 05 04 08 01 03 05 98 F3 EF 3C 00"},
      {"x5_hello_frame_first",
       "00 01 06 11 44 33 22 11 01 01 01 02 F4 01 05 04 08 01 03 05 98 F3 EF 3C 00"},
  };
  return kExamples;
}

}  // namespace tpp_fuzz
