// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/tests/vectors/harness/sec_harness.cc sec_harness.cc: the registry of the security harness of a test binary. @ingroup link_tests */
#include "link/tests/vectors/harness/sec_harness.h"

namespace linkvec {
namespace {

SecFactory g_factory = nullptr;

}  // namespace

void RegisterSecurity(SecFactory factory) {
  g_factory = factory;
}

SecFactory Security() {
  return g_factory;
}

}  // namespace linkvec
