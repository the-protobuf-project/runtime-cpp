// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/vectors/parser/step_parse.h step_parse.h: one line of a case (or
 * macro) body into a Step, with every key and value checked. @ingroup link_tests */
#ifndef TPP_TESTS_VEC_STEP_PARSE_H_
#define TPP_TESTS_VEC_STEP_PARSE_H_

#include <string>
#include <vector>

#include "link/tests/vectors/parser/model.h"

namespace linkvec {

/**
 * Parses the tokens of one step line (verb first; "run" included, as Op::kRun with the
 * macro name in pos). On failure returns false with the reason in *error. text is the
 * line without its comment and is kept in the step.
 */
bool ParseStep(const std::vector<std::string>& tokens, const std::string& text, int line,
               Step* out, std::string* error);

}  // namespace linkvec

#endif  // TPP_TESTS_VEC_STEP_PARSE_H_
