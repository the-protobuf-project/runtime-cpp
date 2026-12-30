// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/adapters/nanopb/tests/negative.cc The same in C++: the CodecFor of the
 * message with the bound BOUND, which compiles or fails at the static assert
 * (negative_test.sh). @ingroup link_nanopb */
#include "adapter_test.pb.h"
#include "tpp/link/nanopb.hpp"

#ifndef BOUND
#define BOUND 140u
#endif

TPP_LINK_NANOPB_CODEC_FOR(tpp_adapter_test_Sample, tpp_adapter_test_Sample, BOUND);
