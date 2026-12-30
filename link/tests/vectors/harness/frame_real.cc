// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/vectors/harness/frame_real.cc frame_real.cc: binds FrameApi to the
 * real frame functions. The only file of the harness that needs the frame library.
 * @ingroup link_tests */
#include "link/tests/vectors/harness/frame_real.h"

#include "tpp/link/frame/cobs.h"
#include "tpp/link/frame/crc32.h"

namespace linkvec {

/// The table of the real frame functions: tpp_link_crc32_update, tpp_link_crc32_packet,
/// tpp_link_cobs_encode and tpp_link_cobs_decode.
const FrameApi& RealFrame() {
  static const FrameApi api = {&tpp_link_crc32_update, &tpp_link_crc32_packet,
                               &tpp_link_cobs_encode, &tpp_link_cobs_decode};
  return api;
}

}  // namespace linkvec
