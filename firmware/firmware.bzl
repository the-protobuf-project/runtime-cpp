# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
"""The Bazel macros of the firmware member: one library per module, and its tests, as firmware/CMakeLists.txt builds them.

A module is a folder with include/tpp/firmware/<module>/ and src/ (docs/layout.md). Its library may include the modules below it in MODULES, the umbrella
folder include/ (tpp/hw.h) and the C++ API of Link; tools/check_layers.sh fails an include that points up. C++20, no exceptions, no RTTI, no heap.
"""

load("@rules_cc//cc/common:cc_info.bzl", "CcInfo")
load("@tpp_runtime_cc.link//bazel:cc.bzl", "cc_library", "cc_test")
load("@tpp_runtime_cc.link//bazel:language.bzl", "CXX_OPTS", "C_OPTS")

# The modules, from the bottom, as modules.cmake lists them; a module's library depends on every module before it.
MODULES = ["common", "parts", "health", "pins", "store", "core", "claim", "settings", "grant", "effects", "transport", "app"]

def tpp_fw_module(name):
    """The library of one module of firmware/: its public headers and its sources, over the modules below it.

    Args:
        name: The module, one of MODULES; the macro is called in firmware/<name>/BUILD.bazel.
    """
    below = MODULES[:MODULES.index(name)]
    cc_library(
        name = name,
        hdrs = native.glob(["include/**/*.hpp", "include/**/*.h"], allow_empty = True),
        srcs = native.glob(["src/*.cpp", "src/*.hpp", "src/*.h"], allow_empty = True),
        includes = ["include"],
        cxxopts = CXX_OPTS,
        visibility = ["//:__subpackages__"],
        deps = ["//" + m for m in below] + ["//:hw_api", "//:link_deps"],
    )

def tpp_fw_tests(names, extra = {}, deps = [], **kwargs):
    """A test program per name, NAME.cpp of the calling folder, with the support of firmware/testing (the simulated chip and Link's memory transport).

    Args:
        names: The tests; each is NAME.cpp, and the target is NAME.
        extra: More sources of a test, by its name (e.g. a C owner of the C API).
        deps: More libraries of every test.
        **kwargs: Passed to every cc_test (size, timeout, tags).
    """
    for t in names:
        cc_test(
            name = t,
            srcs = [t + ".cpp"] + extra.get(t, []) + native.glob(["*.hpp", "*.h"], allow_empty = True),
            conlyopts = C_OPTS,
            cxxopts = CXX_OPTS,
            deps = ["//testing:support"] + deps,
            **kwargs,
        )

def _headers_of_impl(ctx):
    headers = [dep[CcInfo].compilation_context.headers for dep in ctx.attr.deps]
    return [DefaultInfo(files = depset(transitive = headers), runfiles = ctx.runfiles(transitive_files = depset(transitive = headers)))]

headers_of = rule(
    doc = "Every header that the libraries in deps reach, as files: the data of a check that compiles headers on their own (link/bazel/checks/check_headers.sh).",
    implementation = _headers_of_impl,
    attrs = {"deps": attr.label_list(providers = [CcInfo], doc = "The libraries whose headers, and those of all they depend on, are given.")},
)

def repo_includes(here, link):
    """-I flags for folders of this module and of link, from the execution root, where a module that is not the main one is under external/.

    Args:
        here: folders of this module
        link: folders of tpp_runtime_cc.link
    Returns:
        the flags, here's first
    """
    roots = [(Label("//:BUILD.bazel").workspace_root, d) for d in here] + [(Label("@tpp_runtime_cc.link//:BUILD.bazel").workspace_root, d) for d in link]
    return ["-I" + "/".join([p for p in [root, d] if p]) for root, d in roots]
