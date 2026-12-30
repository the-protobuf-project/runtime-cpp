// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/vectors/runner/runner_sec.cc runner_sec.cc: the protected sessions of
 * a link case (vectors.md "Protected sessions"): the harness of a required side and the
 * two steps that only set something. @ingroup link_tests */
#include "link/tests/vectors/parser/bytes.h"
#include "link/tests/vectors/runner/runner.h"

namespace linkvec {

/// When the case is a required side, makes the security harness and enables security;
/// false (and a failure) when it cannot.
bool Runner::SetupSecurity() {
  if (!case_.link.secure) {
    return true;  // an off side: a build with security behaves as one without
  }
  const SecFactory make = Security();
  if (make == nullptr) {
    FailAt(case_.line,
           "this binary cannot run protected sessions (no security build or no crypto "
           "provider): the case should have been skipped");
    return false;
  }
  sec_ = make();
  const std::string why = sec_->Enable(link_, case_.link);
  if (!why.empty()) {
    FailAt(case_.line, "tpp_link_security_enable: " + why);
    return false;
  }
  return true;
}

/// The steps ephemeral and send_counter, given to the security harness.
void Runner::DoSecurity(const Step& s) {
  if (sec_ == nullptr) {
    Fail(s.text +
         ": the link of this case is not a required side (the link line has no "
         "security=required)");
    return;
  }
  if (s.op == Op::kEphemeral) {
    Bytes key;
    (void)ParseBytes(s.pos, &key);
    sec_->Ephemeral(key);
    return;
  }
  std::uint32_t counter = 0;
  (void)ParseHex32(s.pos, &counter);
  const std::string why = sec_->SetCounter(link_, counter);
  if (!why.empty()) {
    Fail("send_counter: " + why);
  }
}

}  // namespace linkvec
