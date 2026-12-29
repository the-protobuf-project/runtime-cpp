# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
"""The targets of the security tests: the host provider over Mbed TLS (link/tests/security/provider), and the skip of every test that needs it on a machine that gives no Mbed TLS folder."""

load("@mbedtls//:defs.bzl", "AVAILABLE")
load("@rules_cc//cc:defs.bzl", "cc_library")
load("@rules_shell//shell:sh_test.bzl", "sh_test")
load("//link:options.bzl", "needs_features")
load("//tools/bazel:defs.bzl", "tpp_cc_library", "tpp_cc_test")
load("//tools/bazel:language.bzl", "C_STD")

SKIP_MESSAGE = """security tests: SKIPPED, no Mbed TLS folder was given. The tests need Mbed TLS 3.6 (Apache-2.0, https://github.com/Mbed-TLS/mbedtls, 3.6.5 tested) as a test-only \
provider and never download it: set the folder in user.bazelrc with common --repo_env=TPP_MBEDTLS_DIR=/path/to/mbedtls (see link/tests/security/provider/README.md)."""

_MBED_SRCS = ["library/md.c", "library/sha256.c", "library/chachapoly.c", "library/chacha20.c", "library/poly1305.c", "library/platform_util.c", "library/constant_time.c", "3rdparty/everest/library/Hacl_Curve25519_joined.c"]

def security_provider(name):
    """Declares :provider (the crypto interface over Mbed TLS) or, without the Mbed TLS folder, the test that says why it is missing.

    Args:
        name: The target of the provider library.
    """
    if not AVAILABLE:
        sh_test(name = "skipped_test", srcs = ["skipped.sh"], args = [SKIP_MESSAGE], size = "small", target_compatible_with = ["@platforms//:incompatible"])
        return
    cc_library(
        name = "mbedtls_config",
        hdrs = ["provider/tpp_mbedtls_config.h"],
        includes = ["provider"],
    )
    cc_library(
        name = "mbedtls_lib",
        srcs = ["@mbedtls//:" + f for f in _MBED_SRCS],
        copts = ["-w", "-std=" + C_STD, "-DMBEDTLS_CONFIG_FILE=\\\"tpp_mbedtls_config.h\\\""],
        deps = [":mbedtls_config", "@mbedtls//:headers"],
    )
    cc_library(
        name = name,
        testonly = True,
        srcs = ["provider/provider.c"],
        hdrs = ["provider/provider.h"],
        copts = ["-w", "-std=" + C_STD, "-DMBEDTLS_CONFIG_FILE=\\\"tpp_mbedtls_config.h\\\""],
        includes = ["provider"],
        visibility = ["//link/drivers/mqtt:__pkg__", "//link/tests/cpp:__pkg__", "//link/tests/interop:__pkg__"],
        deps = [":mbedtls_config", ":mbedtls_lib", "//link:headers"],
    )

def security_vec(name):
    """Declares the library that makes protected sessions available to the vector runner (vec_security.cc); only with the Mbed TLS folder.

    Args:
        name: The target name; tests link it with alwayslink so that its static initializer runs.
    """
    if not AVAILABLE:
        return
    tpp_cc_library(
        name = name,
        testonly = True,
        srcs = ["vec_security.cc", "fixed_crypto.h"],
        alwayslink = True,
        visibility = ["//link/tests/vectors:__pkg__"],
        deps = [":counter_hook", ":provider", "//link/tests/vectors:linkvec"],
    )

def security_pair(name):
    """Declares the library of two links on a wire that a test can change (pair.h); only with the Mbed TLS folder.

    Args:
        name: The target name.
    """
    if not AVAILABLE:
        return
    tpp_cc_library(
        name = name,
        testonly = True,
        srcs = ["pair.cc"],
        hdrs = ["pair.h", "fixed_crypto.h"],
        deps = [":provider", "//link"],
    )

def security_test(name, security = False, **kwargs):
    """A C++ test that needs the provider; defined only when the Mbed TLS folder is given.

    Args:
        name: Target name.
        security: True when the test needs the core built with --//link:security=true (it is then skipped, as incompatible, without the option).
        **kwargs: Passed to tpp_cc_test; the provider and hex.h are added to deps.
    """
    if not AVAILABLE:
        return
    deps = kwargs.pop("deps", []) + [":provider", ":hex"]
    tpp_cc_test(name = name, deps = deps, target_compatible_with = needs_features(["security"]) if security else [], **kwargs)
