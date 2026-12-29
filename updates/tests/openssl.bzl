# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
"""Gives the tests of updates their crypto library: a folder on this machine that the user names. Nothing is downloaded and nothing is copied.

OpenSSL 3 (Apache-2.0, https://github.com/openssl/openssl) is read from the folder that the repo environment variable TPP_OPENSSL_DIR names, for example
"--repo_env=TPP_OPENSSL_DIR=/opt/homebrew/opt/openssl@3" in user.bazelrc. The folder holds include/openssl and lib/libcrypto.a. The repository @openssl that this extension
makes holds symlinks to the headers and to the static libcrypto, and a defs.bzl that says whether they were found. Without the variable the repository is empty, AVAILABLE is
False and the tests that need it are replaced by one that says SKIPPED (tests/defs.bzl). It is a test-only provider of SHA-256 and Ed25519: a device links its own library.
"""

_ENV = "TPP_OPENSSL_DIR"

_BUILD = """load("@rules_cc//cc:defs.bzl", "cc_library")

package(default_visibility = ["//visibility:public"])

# The headers and the static libcrypto of the folder that TPP_OPENSSL_DIR names.
cc_library(
    name = "crypto",
    srcs = ["lib/libcrypto.a"],
    hdrs = %s,
    includes = ["include"],
    linkopts = select({"@platforms//os:linux": ["-ldl", "-lpthread"], "//conditions:default": []}),
)
"""

def _openssl_dir_impl(rctx):
    path = rctx.getenv(_ENV, "")
    found = False
    version = ""
    hdrs = []
    if path:
        for f in ["include/openssl/evp.h", "include/openssl/opensslv.h", "lib/libcrypto.a"]:
            if not rctx.path(path + "/" + f).exists:
                fail("%s=%s has no %s: it must be an OpenSSL 3 installation (headers and libcrypto.a)" % (_ENV, path, f))
        for e in rctx.path(path + "/include/openssl").readdir():
            if e.basename.endswith(".h"):
                rctx.symlink(e, "include/openssl/" + e.basename)
                hdrs.append("include/openssl/" + e.basename)
        rctx.symlink(path + "/lib/libcrypto.a", "lib/libcrypto.a")
        for line in rctx.read(path + "/include/openssl/opensslv.h").splitlines():
            if "OPENSSL_VERSION_STR" in line and '"' in line:
                version = line.split('"')[1]
        if not version.startswith("3."):
            fail("%s=%s is OpenSSL %s: the provider is written for OpenSSL 3" % (_ENV, path, version or "of an unknown version"))
        found = True
    rctx.file("BUILD.bazel", (_BUILD % repr(hdrs)) if found else "")
    rctx.file("defs.bzl", "AVAILABLE = %s\nVERSION = %s\n" % (found, repr(version)))

openssl_dir = repository_rule(
    implementation = _openssl_dir_impl,
    environ = [_ENV],
    doc = "The repository @openssl: the headers and libcrypto.a of the folder that TPP_OPENSSL_DIR names, or nothing.",
)

def _openssl_impl(module_ctx):
    openssl_dir(name = "openssl")
    return module_ctx.extension_metadata(reproducible = False)

openssl = module_extension(
    implementation = _openssl_impl,
    doc = "Makes @openssl. Use it in the root module: openssl = use_extension(\"//updates/tests:openssl.bzl\", \"openssl\"); use_repo(openssl, \"openssl\").",
)
