// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/fuzz/reassembly/reassembly_check.h
 * The checks of the reassembly fuzz target (the public API of the core, tpp/link.h): a
 * link brought to OPEN by a scripted peer, then driven by the steps of the input
 * (reassembly_script.h): hostile DATA and ACK packets, the clock, poll_send and publish.
 * Every check aborts through TPP_FUZZ_CHECK on a violated invariant.
 * @ingroup link_fuzz */
#ifndef TPP_FUZZ_REASSEMBLY_CHECK_H_
#define TPP_FUZZ_REASSEMBLY_CHECK_H_

#include <cstddef>
#include <cstdint>

namespace tpp_fuzz {

/**
 * The reassembly fuzz target. After every step: the guard bytes of the state block are
 * untouched, the counters only grow, next_deadline is not in the past by more than the
 * step, and poll_send never returns more than the unit size and never loops long. Every
 * delivered payload is at most max_message and equals the bytes that the fragments
 * carried in order, and no acknowledged seq is delivered twice. At exit the process
 * prints what was exercised (deliveries, publishes) on stderr.
 */
void CheckReassembly(const std::uint8_t* data, std::size_t size);

}  // namespace tpp_fuzz

#endif  // TPP_FUZZ_REASSEMBLY_CHECK_H_
