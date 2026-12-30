// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/ctl/src/set_value.hpp set_value.hpp: what set.cpp asks of
 * set_value.cpp: one plain value of a field from its text. Not for a program that uses
 * the client. @ingroup fw_ctl */
#ifndef TPP_CTL_SRC_SET_VALUE_HPP_
#define TPP_CTL_SRC_SET_VALUE_HPP_

#include <string>
#include <string_view>

#include <pb_common.h>

#include "tpp/ctl/table.hpp"

namespace tpp::ctl {

/// Writes one plain value at its place. @param row the field @param field where nanopb
/// has it @param at where it is written @param text the value
/// @return "", or what is wrong
std::string Plain(const FieldRow& row, const pb_field_iter_t& field, void* at,
                  std::string_view text);

}  // namespace tpp::ctl

#endif  // TPP_CTL_SRC_SET_VALUE_HPP_
