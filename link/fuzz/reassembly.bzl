# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
"""The source lists of the reassembly fuzz target (fuzz/BUILD.bazel)."""

# The link under test, the scripted peer and the checks: they use the public API of the core only.
REASSEMBLY_SRCS = [
    "reassembly/reassembly_check.cc",
    "reassembly/reassembly_drain.cc",
    "reassembly/reassembly_input.cc",
    "reassembly/reassembly_link.cc",
    "reassembly/reassembly_model.cc",
    "reassembly/reassembly_script.cc",
    "reassembly/reassembly_steps.cc",
]

REASSEMBLY_HDRS = [
    "reassembly/reassembly_check.h",
    "reassembly/reassembly_link.h",
    "reassembly/reassembly_model.h",
    "reassembly/reassembly_script.h",
]
