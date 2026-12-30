// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/vectors/harness/frame_real.h frame_real.h: the frame functions of the
 * C core (the headers of tpp/link/frame) as a FrameApi table. @ingroup link_tests */
#ifndef TPP_TESTS_VEC_FRAME_REAL_H_
#define TPP_TESTS_VEC_FRAME_REAL_H_

#include "link/tests/vectors/harness/funcs.h"

namespace linkvec {

/** The table of tpp_link_crc32_update, tpp_link_crc32_packet, tpp_link_cobs_encode and
 * tpp_link_cobs_decode. */
const FrameApi& RealFrame();

}  // namespace linkvec

#endif  // TPP_TESTS_VEC_FRAME_REAL_H_
