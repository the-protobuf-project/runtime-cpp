// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/adapters/nanopb/tests/negative.c A message of the test proto behind the
 * adapter's macro, with the bound BOUND: compiles, or fails at the static assert
 * (negative_test.sh). @ingroup link_nanopb */
#include "adapter_test.pb.h"
#include "tpp/link/nanopb.h"

#ifndef BOUND
#define BOUND 140u
#endif

TPP_LINK_NANOPB_DEFINE(tpp_adapter_test_Sample, BOUND);
