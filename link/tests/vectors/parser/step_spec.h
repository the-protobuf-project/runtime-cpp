// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/vectors/parser/step_spec.h step_spec.h: the grammar of the steps as
 * data: for each verb its positional value, its keys and its arrow. @ingroup link_tests
 */
#ifndef TPP_TESTS_VEC_STEP_SPEC_H_
#define TPP_TESTS_VEC_STEP_SPEC_H_

#include <cstdint>
#include <string>
#include <vector>

#include "link/tests/vectors/parser/model.h"

namespace linkvec {

/** The kind of a value: decimal up to 32 or 64 bits, 8 hex digits, bytes, 0 or 1, a name
 * checked later, bytes or ERROR. */
enum class Ty : std::uint8_t {
  kNone,
  kDec32,
  kDec64,
  kHex32,
  kBytes,
  kBit,
  kName,
  kBytesOrError
};

/** One key=value argument of a verb. */
struct KeySpec {
  /** The key; null ends the list. */
  const char* key;
  /** The kind of its value. */
  Ty ty;
  /** True when the step must have it. */
  bool required;
};

/** The grammar of one verb. */
struct Spec {
  /** First word of the step. */
  const char* verb;
  /** For "got": the second word (message, request, result, event); else null. */
  const char* sub;
  /** The operation. */
  Op op;
  /** The positional value before the keys, or kNone. */
  Ty pos;
  /** The value after "->", or kNone when the step has no arrow. */
  Ty arrow;
  /** The keys it accepts. */
  KeySpec keys[5];
};

/** Finds the spec of the step whose words are tokens (never empty); null when no step has
 * this name. */
const Spec* FindSpec(const std::vector<std::string>& tokens);

/** True when v is a valid value of kind ty. */
bool CheckValue(Ty ty, const std::string& v);

/** The kind of value in words, for an error message. */
const char* TyText(Ty ty);

}  // namespace linkvec

#endif  // TPP_TESTS_VEC_STEP_SPEC_H_
