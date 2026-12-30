// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/vectors/harness/links.h links.h: the "link" line of a case: key=value
 * pairs that fill a LinkKeys. @ingroup link_tests */
#ifndef TPP_TESTS_VEC_LINKS_H_
#define TPP_TESTS_VEC_LINKS_H_

#include <string>

#include "link/tests/vectors/parser/model.h"

namespace linkvec {

/** Applies one key=value of a "link" line to keys; false with a message in *error for an
 * unknown key or a bad value. */
bool ApplyLinkKey(const std::string& key, const std::string& value, LinkKeys* keys,
                  std::string* error);

/** The keys of protected sessions: security=off|required, key_id=N, keys=ID:KEY,...;
 * false with a message in *error for another key or a bad value. */
bool ApplySecurityKey(const std::string& key, const std::string& value, LinkKeys* keys,
                      std::string* error);

/** Checks the keys of a finished "link" configuration that depend on each other (digests
 * need names+1 entries). */
bool CheckLinkKeys(const LinkKeys& keys, std::string* error);

}  // namespace linkvec

#endif  // TPP_TESTS_VEC_LINKS_H_
