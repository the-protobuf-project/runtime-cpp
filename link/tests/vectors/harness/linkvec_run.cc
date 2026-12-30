// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/vectors/harness/linkvec_run.cc linkvec_run.cc: main of the
 * command-line runner: linkvec_run FILE [CASE]. @ingroup link_tests */
#include "link/tests/vectors/harness/driver.h"
#include "link/tests/vectors/harness/frame_real.h"

/// Runs the vector files of the command line against the real frame code; the result of
/// RunMain.
int main(int argc, char* const* argv) {
  return linkvec::RunMain(argc, argv, linkvec::RealFrame());
}
