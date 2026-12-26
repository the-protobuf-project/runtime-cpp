"""The source lists of the reassembly fuzz target (fuzz/BUILD.bazel)."""

# The link under test, the scripted peer and the checks: they use the public API of the core only.
REASSEMBLY_SRCS = [
    "reassembly_check.cc",
    "reassembly_drain.cc",
    "reassembly_link.cc",
    "reassembly_model.cc",
    "reassembly_script.cc",
    "reassembly_steps.cc",
]

REASSEMBLY_HDRS = [
    "reassembly_check.h",
    "reassembly_link.h",
    "reassembly_model.h",
    "reassembly_script.h",
]
