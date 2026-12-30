// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/can/vectors/vec_util.hpp Helpers of the runner of can.linkvec
 * (vec_run.cc, vec_flow.cc): hex, numbers, and the functions of the engine that need a
 * state (can_rx, can_fc_seq, can_fc_parse). Tests only. @ingroup link_can */
#ifndef TPP_LINK_DRIVERS_CAN_VEC_UTIL_HPP_
#define TPP_LINK_DRIVERS_CAN_VEC_UTIL_HPP_

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace vec {

/// The arguments of one function line, by name.
using Args = std::map<std::string, std::string>;

/// The bytes of a hex string; "-" is none.
std::vector<uint8_t> unhex(const std::string& s);

/// A hex string of n bytes; none is "-".
std::string hex(const uint8_t* d, size_t n);

/// Eight hex digits of an identifier.
std::string id8(uint32_t id);

/// The number of an argument (decimal, or 0x).
uint32_t num(const Args& a, const char* k);

/// The number of an argument written in hex (an identifier).
uint32_t hexnum(const Args& a, const char* k);

/// can_fc_parse: the kind of an FC and its BS and STmin.
std::string can_fc_parse(const Args& a);

/// can_rx: the items in order, then ctr= when with_ctr.
std::string can_rx(const Args& a, bool with_ctr);

/// can_fc_seq: the FCs of a sender in a series (docs/vectors.md).
std::string can_fc_seq(const Args& a);

}  // namespace vec

#endif  // TPP_LINK_DRIVERS_CAN_VEC_UTIL_HPP_
