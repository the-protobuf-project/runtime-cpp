# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
"""The targets of the updates tests: a C test, and the skip of every test that needs OpenSSL 3 on a machine that gives no folder (TPP_OPENSSL_DIR, tests/openssl.bzl)."""

load("@openssl//:defs.bzl", "AVAILABLE")
load("@rules_cc//cc:defs.bzl", "cc_library", "cc_test")
load("@rules_shell//shell:sh_test.bzl", "sh_test")
load("@updates_vectors//:defs.bzl", VECTORS = "AVAILABLE")
load("//tools/bazel:defs.bzl", "tpp_cc_test")
load("//tools/bazel:language.bzl", "C_OPTS")

SKIP_MESSAGE = """updates tests: SKIPPED, no OpenSSL folder was given. The tests need OpenSSL 3 (Apache-2.0, https://github.com/openssl/openssl) as a test-only provider of SHA-256 and \
Ed25519 and never download it: set the folder in user.bazelrc with common --repo_env=TPP_OPENSSL_DIR=/path/to/openssl (docs/updates.md)."""

def updates_test(name, srcs, deps = [], data = [], args = [], openssl = True, **kwargs):
    """A C test of the updates member; with openssl = True it is replaced by one that says SKIPPED when no OpenSSL folder was given.

    Args:
        name: Target name.
        srcs: The C sources of the test.
        deps: Libraries.
        data: Files the test reads.
        args: Arguments of the test.
        openssl: True when the test needs the provider (added to its deps).
        **kwargs: Passed to cc_test.
    """
    if openssl and not AVAILABLE:
        sh_test(name = name, srcs = ["//updates/tests:skipped.sh"], args = [SKIP_MESSAGE], size = "small", target_compatible_with = ["@platforms//:incompatible"])
        return
    if data and not VECTORS:
        sh_test(name = name, srcs = ["//updates/tests:skipped.sh"], args = ["updates tests: SKIPPED, the module tpp_link has no updates/vectors (docs/updates.md)."], size = "small", target_compatible_with = ["@platforms//:incompatible"])
        return
    cc_test(name = name, srcs = srcs, deps = deps + (["//updates/tests:openssl_crypto"] if openssl else []), data = data, args = args, conlyopts = C_OPTS, **kwargs)

def updates_cc_test(name, srcs, deps = [], **kwargs):
    """A googletest C++ test of the updates member; replaced by one that says SKIPPED when no OpenSSL folder was given.

    Args:
        name: Target name.
        srcs: The C++ sources of the test.
        deps: Libraries.
        **kwargs: Passed to tpp_cc_test.
    """
    if not AVAILABLE:
        sh_test(name = name, srcs = ["//updates/tests:skipped.sh"], args = [SKIP_MESSAGE], size = "small", target_compatible_with = ["@platforms//:incompatible"])
        return
    tpp_cc_test(name = name, srcs = srcs, deps = deps + ["//updates/tests:openssl_crypto"], **kwargs)

def updates_library(name, srcs, hdrs, deps = [], **kwargs):
    """A C library of test code (the fakes, the readers of vector files), with the repository C flags.

    Args:
        name: Target name.
        srcs: C sources.
        hdrs: Headers.
        deps: Libraries.
        **kwargs: Passed to cc_library.
    """
    cc_library(name = name, testonly = True, srcs = srcs, hdrs = hdrs, deps = deps, conlyopts = C_OPTS, **kwargs)
