# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
"""The targets of the nanopb adapter: its library, its test messages, its tests, and the skip of all of them on a machine that gives no nanopb folder."""

load("@nanopb//:defs.bzl", "AVAILABLE")
load("@rules_shell//shell:sh_test.bzl", "sh_test")
load("//link/bazel:cc.bzl", "cc_library", "cc_test")
load("//link/bazel:defs.bzl", "tpp_cc_library", "tpp_cc_test")
load("//link/bazel:language.bzl", "CXX_STD", "C_OPTS", "C_STD", "WARNINGS", "WERROR_OPTS")

SKIP_MESSAGE = """nanopb adapter: SKIPPED, no nanopb folder was given. The adapter needs nanopb (zlib licence, source https://github.com/nanopb/nanopb, 0.4.9.3 tested) and \
never downloads it: set the folder in user.bazelrc with common --repo_env=TPP_NANOPB_DIR=/path/to/nanopb (see link/adapters/nanopb/README.md)."""

# The machine flags of the embedded platforms, as link/bazel/defs.bzl has them (private there).
_MACHINE_OPTS = select({
    "//link/bazel/platforms:is_cortex_m4": ["-mcpu=cortex-m4", "-mthumb", "-mfloat-abi=soft"],
    "//link/bazel/platforms:is_cortex_m4f": ["-mcpu=cortex-m4", "-mthumb", "-mfloat-abi=hard", "-mfpu=fpv4-sp-d16"],
    "//link/bazel/platforms:is_cortex_m0plus": ["-mcpu=cortex-m0plus", "-mthumb", "-mfloat-abi=soft"],
    "//link/bazel/platforms:is_cortex_m33": ["-mcpu=cortex-m33", "-mthumb", "-mfloat-abi=soft"],
    "//link/bazel/platforms:is_rv32imc": ["-march=rv32imc", "-mabi=ilp32"],
    "//link/bazel/platforms:is_rv32imac": ["-march=rv32imac", "-mabi=ilp32"],
    "//conditions:default": [],
})

# Code that includes nanopb's pb.h cannot use -Wpedantic with -Werror on the GNU embedded toolchains: pb.h includes <limits.h>, whose #include_next they
# call a GCC extension. The libraries below take the other warnings of the repository (C_OPTS without -Wpedantic) and nanopb's own files and the generated
# ones only the language standard; the tests of the host (C_OPTS) keep every flag.
_OWN_OPTS = ["-std=" + C_STD] + [w for w in WARNINGS if w != "-Wpedantic"] + WERROR_OPTS

_OWN_CXX_OPTS = ["-std=" + CXX_STD, "-fno-exceptions", "-fno-rtti"] + [w for w in WARNINGS if w != "-Wpedantic"] + WERROR_OPTS

def _cc_library(name, **kwargs):
    """A C++ library with the machine flags and the warnings of _OWN_CXX_OPTS."""
    cc_library(name = name, cxxopts = _OWN_CXX_OPTS, copts = _MACHINE_OPTS, **kwargs)

def _c_library(name, opts, **kwargs):
    """A C library with the machine flags and the given warnings."""
    cc_library(name = name, conlyopts = opts, copts = _MACHINE_OPTS, **kwargs)

_NANOPB_FILES = ["pb_common", "pb_encode", "pb_decode"]

# The copies of the files that nanopb's generator writes (tests/regen.sh checks them): the set, the path, the folder of the copy in bazel-bin.
_GENERATED = {
    "gen": [
        ("test", ["adapter_test.pb.h", "adapter_test.pb.c"]),
        ("starter", ["acme/thermo/v1/thermo.pb.h", "acme/thermo/v1/thermo.pb.c", "google/protobuf/duration.pb.h", "google/protobuf/duration.pb.c"]),
    ],
    "gen_bare": [("bare", ["adapter_test.pb.h"])],
    "gen_small": [("small", ["adapter_test.pb.h"])],
}

def _copies():
    """Copies every golden file to the path that its #include names; returns the .c files of the first folder."""
    srcs = []
    for out_dir, sets in _GENERATED.items():
        for case, files in sets:
            for f in files:
                native.genrule(
                    name = "%s_%s" % (out_dir, f.replace("/", "_").replace(".", "_")),
                    srcs = ["tests/golden/%s/%s.golden" % (case, f)],
                    outs = ["%s/%s" % (out_dir, f)],
                    cmd = "cp $< $@",
                )
                if out_dir == "gen" and f.endswith(".c"):
                    srcs.append("gen/" + f)
    return srcs

def _skipped():
    """Without nanopb: the libraries exist but are incompatible with every platform (so a build of //... or a cross build skips them), and one test says why."""
    print(SKIP_MESSAGE)  # buildifier: disable=print
    for lib in ["nanopb", "adapter", "adapter_cpp", "starter_codecs", "starter_codecs_cpp"]:
        cc_library(name = lib, target_compatible_with = ["@platforms//:incompatible"])
    sh_test(name = "skipped_test", srcs = ["tests/skipped.sh"], args = [SKIP_MESSAGE], size = "small", target_compatible_with = ["@platforms//:incompatible"])

def nanopb_adapter(name):
    """Declares the library of the adapter, the test messages and the tests; without nanopb only a test that says so.

    Args:
        name: The group of the public libraries: the targets nanopb, adapter and adapter_cpp, or the test that says why they are missing.
    """
    if not AVAILABLE:
        _skipped()
        native.filegroup(name = name, srcs = [":nanopb", ":adapter", ":adapter_cpp"])
        return
    generated = _copies()
    _c_library(
        name = "nanopb",
        opts = ["-std=" + C_STD],
        srcs = ["@nanopb//:%s.c" % f for f in _NANOPB_FILES],
        deps = ["@nanopb//:headers"],
    )
    _c_library(
        name = "adapter",
        opts = _OWN_OPTS,
        hdrs = ["include/tpp/link/nanopb.h"],
        includes = ["include"],
        deps = [":nanopb", "//link:typed"],
    )
    tpp_cc_library(
        name = "adapter_cpp",
        hdrs = ["include/tpp/link/nanopb.hpp"],
        includes = ["include"],
        deps = [":adapter", "//link:cpp"],
    )
    native.filegroup(name = name, srcs = [":nanopb", ":adapter", ":adapter_cpp"])
    _c_library(
        name = "payloads",
        opts = ["-std=" + C_STD],
        srcs = generated,
        hdrs = [":gen_acme_thermo_v1_thermo_pb_h", ":gen_adapter_test_pb_h", ":gen_google_protobuf_duration_pb_h"],
        includes = ["gen"],
        deps = [":nanopb"],
    )
    _c_library(
        name = "starter_codecs",
        opts = _OWN_OPTS,
        srcs = ["tests/starter_codecs.c", "tests/vectors.h"],
        deps = [":adapter", ":payloads"],
    )
    _cc_library(
        name = "starter_codecs_cpp",
        srcs = ["tests/starter_codecs.cc", "tests/vectors.h"],
        deps = [":adapter_cpp", ":payloads"],
    )
    cc_test(
        name = "c_test",
        srcs = ["tests/c_test.c", "tests/c_test_sample.h", "tests/vectors.h"],
        conlyopts = C_OPTS,
        size = "small",
        deps = [":adapter", ":payloads"],
    )
    tpp_cc_test(
        name = "cpp_test",
        srcs = ["tests/cpp_test.cc", "tests/vectors.h"],
        size = "small",
        deps = [":adapter_cpp", ":payloads"],
    )
    sh_test(
        name = "negative_test",
        srcs = ["tests/negative_test.sh"],
        size = "small",
        args = [
            "$(rootpath @nanopb//:pb.h)",
            "$(rootpath include/tpp/link/nanopb.h)",
            "$(rootpath //link:include/tpp/link.h)",
            "$(rootpath //link:include/tpp/link/cpp/codec.hpp)",
            "$(rootpath gen_bare/adapter_test.pb.h)",
            "$(rootpath gen_small/adapter_test.pb.h)",
            "$(rootpath gen/adapter_test.pb.h)",
        ],
        data = [
            "@nanopb//:pb.h",
            "@nanopb//:pb_common.h",
            "@nanopb//:pb_encode.h",
            "@nanopb//:pb_decode.h",
            "include/tpp/link/nanopb.h",
            "include/tpp/link/nanopb.hpp",
            "//link:public_headers",
            "//link:include/tpp/link.h",
            "//link:include/tpp/link/cpp/codec.hpp",
            "//link:include/tpp/link/cpp/status.hpp",
            "gen_bare/adapter_test.pb.h",
            "gen_small/adapter_test.pb.h",
            "gen/adapter_test.pb.h",
            "tests/negative.c",
            "tests/negative.cc",
        ],
    )
    sh_test(
        name = "no_alloc_test",
        srcs = ["tests/no_alloc_test.sh"],
        size = "small",
        args = ["$(rootpaths :nanopb)"],
        data = [":nanopb"],
    )
