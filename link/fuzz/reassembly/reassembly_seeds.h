// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/fuzz/reassembly/reassembly_seeds.h
 * The seed corpus of the reassembly target: inputs (reassembly_script.h) made of valid
 * fragment sequences, whole and fragmented, acknowledged and best effort, on every
 * binding, and a few of the things that the input may break.
 * @ingroup link_fuzz */
#ifndef TPP_FUZZ_REASSEMBLY_SEEDS_H_
#define TPP_FUZZ_REASSEMBLY_SEEDS_H_

#include <string>
#include <utility>
#include <vector>

#include "link/fuzz/common/fuzz_util.h"

namespace tpp_fuzz {

/** The seed inputs of the reassembly target as (file name stem, bytes). */
std::vector<std::pair<std::string, Bytes>> ReassemblySeeds();

}  // namespace tpp_fuzz

#endif  // TPP_FUZZ_REASSEMBLY_SEEDS_H_
