# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
"""The vector files that need a build option of //:link, so that they are left out when the option is off.

A vector file is one test (vec_<name>); a file that holds even one case that needs calls or the stream binding cannot pass with the option off.
Bazel marks the test incompatible (needs_features in link/options.bzl); CMakeLists.txt in this folder reads the same lists and registers no test for them.
streaming.linkvec needs the feature "streaming" (which needs calls).
"""

NEEDS_CALLS = [
    "bad_input.linkvec",
    "calls.linkvec",
    "crc_binding.linkvec",
    "examples.linkvec",
    "reliability.linkvec",
    "scheduler.linkvec",
    "security.linkvec",
    "security_streaming.linkvec",
    "session.linkvec",
    "setup.linkvec",
]

NEEDS_STREAMING = [
    "security_streaming.linkvec",
    "streaming.linkvec",
]

# The files that hold cases with "link security=required": they run only with --//link:security=true (a build with the option off has no handshake).
NEEDS_SECURITY = [
    "security.linkvec",
    "security_streaming.linkvec",
]

NEEDS_STREAM = [
    "bad_input.linkvec",
    "examples.linkvec",
    "frame.linkvec",
    "stream.linkvec",
]
