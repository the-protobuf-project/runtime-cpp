# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
"""The nanopb side of the starter: the messages that nanopb's generator wrote (copies, see README.md), the byte check of the copies, and what happens when no nanopb folder is given."""

load("@nanopb//:defs.bzl", "AVAILABLE")
load("@rules_cc//cc:defs.bzl", "cc_library")
load("@rules_shell//shell:sh_test.bzl", "sh_test")
load("//tools/bazel:language.bzl", "C_STD")
load(":golden.bzl", "golden_copies")

# The files that nanopb's generator writes for thermo.proto and for google/protobuf/duration.proto, as copies golden/starter_nanopb/PATH.golden (the file of the same name
# in the golden files of the adapter is what tests/regen.sh of the adapter checks against a fresh run of nanopb), and the options file that the plugin writes.
_PB_FILES = [
    "acme/thermo/v1/thermo.pb.c",
    "acme/thermo/v1/thermo.pb.h",
    "google/protobuf/duration.pb.c",
    "google/protobuf/duration.pb.h",
]
_OPTIONS = "acme/thermo/v1/thermo.options"

SKIP_MESSAGE = """starter: nanopb SKIPPED, no nanopb folder was given. The two starter devices and the C host use nanopb (zlib licence, source https://github.com/nanopb/nanopb, \
0.4.9.3 tested) and it is never downloaded: set the folder in user.bazelrc with common --repo_env=TPP_NANOPB_DIR=/path/to/nanopb (see link/examples/starter/README.md). \
Not run without it: //link/examples/starter:computer_test, :cross_test, //link/examples/starter/cpp:computer_test, :cross_test, :codec_test and :replay_stall_test, \
and the programs, the host and the libraries under them. Still run: the golden tests of the generated service files and :nanopb_golden_test."""

def starter_nanopb(name):
    """Declares the copies of nanopb's files, the library of the starter's messages (:payloads) and the byte check of the copies; without nanopb a test that says what is skipped.

    Without a nanopb folder :payloads is incompatible with every platform, so every target that depends on it (the devices, the host, their tests) is skipped.

    Args:
        name: The name of the group of copies: the files are written below the directory of this name, and NAME_srcs and NAME_hdrs are the .c and the .h files.
    """
    golden_copies(name = name, case = "starter_nanopb", files = _PB_FILES)
    if AVAILABLE:
        cc_library(
            name = "payloads",
            srcs = [":" + name + "_srcs"],
            hdrs = [":" + name + "_hdrs"],
            conlyopts = ["-std=" + C_STD],
            includes = [name],
            deps = ["//link/adapters/nanopb:nanopb"],
        )
    else:
        print(SKIP_MESSAGE)  # buildifier: disable=print
        cc_library(name = "payloads", target_compatible_with = ["@platforms//:incompatible"])
        sh_test(name = "nanopb_skipped_test", srcs = ["nanopb_skipped.sh"], args = [SKIP_MESSAGE], size = "small", target_compatible_with = ["@platforms//:incompatible"])

    # The copies equal what nanopb writes (the adapter's golden files) and the options file equals the plugin's. Both are found by the script from its real place, and no inputs of
    # Bazel: "external" keeps the result from being cached.
    sh_test(
        name = "nanopb_golden_test",
        size = "small",
        srcs = ["nanopb_golden_test.sh"],
        args = ["$(rootpath golden/starter_nanopb/%s.golden)" % f for f in _PB_FILES + [_OPTIONS]],
        data = ["golden/starter_nanopb/%s.golden" % f for f in _PB_FILES + [_OPTIONS]],
        tags = ["external"],
    )
