// frame_real.h: the frame functions of the C core (tpp/link/frame/*.h) as a FrameApi table.
#ifndef TPP_TESTS_VEC_FRAME_REAL_H_
#define TPP_TESTS_VEC_FRAME_REAL_H_

#include "link/tests/vectors/harness/funcs.h"

namespace linkvec {

/** The table of tpp_link_crc32_update, tpp_link_crc32_packet, tpp_link_cobs_encode and tpp_link_cobs_decode. */
const FrameApi& RealFrame();

}  // namespace linkvec

#endif  // TPP_TESTS_VEC_FRAME_REAL_H_
