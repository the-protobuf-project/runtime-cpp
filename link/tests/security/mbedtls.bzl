# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
"""Gives the tests of Link security their crypto library: a folder on this machine that the user names. Nothing is downloaded and nothing is copied.

Mbed TLS 3.6 (Apache-2.0, https://github.com/Mbed-TLS/mbedtls) is read from the folder that the repo environment variable TPP_MBEDTLS_DIR names, for example
"--repo_env=TPP_MBEDTLS_DIR=/path/to/mbedtls" in user.bazelrc. The folder is the root of a checkout (it holds include/mbedtls, library and 3rdparty/everest). The repository
@mbedtls that this extension makes holds symlinks to the headers and to the few source files that the host provider compiles (provider/README.md), and a defs.bzl that says whether
they were found. Without the variable the repository is empty, AVAILABLE is False and the tests that need it are skipped with a message (defs.bzl of this folder).
It is a test-only provider: a device links its own PSA Crypto or Mbed TLS.
"""

_ENV = "TPP_MBEDTLS_DIR"
_SOURCES = ["library/md.c", "library/sha256.c", "library/chachapoly.c", "library/chacha20.c", "library/poly1305.c", "library/platform_util.c", "library/constant_time.c", "3rdparty/everest/library/Hacl_Curve25519_joined.c"]
_HEADER_DIRS = ["include/mbedtls", "include/psa", "library", "3rdparty/everest/include/everest", "3rdparty/everest/include/everest/kremlib", "3rdparty/everest/include/everest/kremlin", "3rdparty/everest/include/everest/kremlin/internal", "3rdparty/everest/library/kremlib", "3rdparty/everest/library/legacy", "3rdparty/everest/library"]

_BUILD = """load("@rules_cc//cc:defs.bzl", "cc_library")

package(default_visibility = ["//visibility:public"])

exports_files(%s)

# The headers of Mbed TLS and of Everest; the sources are compiled by link/tests/security/BUILD.bazel with the config of that folder.
cc_library(
    name = "headers",
    hdrs = %s,
    textual_hdrs = %s,
    includes = ["include", "library", "3rdparty/everest/include", "3rdparty/everest/include/everest", "3rdparty/everest/include/everest/kremlib", "3rdparty/everest/library"],
)
"""

def _mbedtls_dir_impl(rctx):
    path = rctx.getenv(_ENV, "")
    found = False
    version = ""
    hdrs = []
    textual = []
    if path:
        missing = [f for f in _SOURCES + ["include/mbedtls/build_info.h"] if not rctx.path(path + "/" + f).exists]
        if missing:
            fail("%s=%s has no %s: it must be the root of an Mbed TLS 3.6 checkout (https://github.com/Mbed-TLS/mbedtls)" % (_ENV, path, ", ".join(missing)))
        for d in _HEADER_DIRS:
            for e in rctx.path(path + "/" + d).readdir():
                if e.basename.endswith(".h") or (e.basename.endswith(".c") and d.startswith("3rdparty/") and e.basename != "Hacl_Curve25519_joined.c"):
                    rctx.symlink(e, d + "/" + e.basename)
                    (hdrs if e.basename.endswith(".h") else textual).append(d + "/" + e.basename)
        for f in _SOURCES:
            rctx.symlink(path + "/" + f, f)
        for line in rctx.read(path + "/include/mbedtls/build_info.h").splitlines():
            if line.startswith("#define MBEDTLS_VERSION_STRING "):
                version = line.split('"')[1]
        if not version.startswith("3.6"):
            fail("%s=%s is Mbed TLS %s: the provider is written for 3.6 (3.6.5 tested)" % (_ENV, path, version or "of an unknown version"))
        found = True
    rctx.file("BUILD.bazel", (_BUILD % (repr(_SOURCES), repr(hdrs), repr(textual))) if found else "")
    rctx.file("defs.bzl", "AVAILABLE = %s\nVERSION = %s\n" % (found, repr(version)))

mbedtls_dir = repository_rule(
    implementation = _mbedtls_dir_impl,
    environ = [_ENV],
    doc = "The repository @mbedtls: the files of the Mbed TLS folder that TPP_MBEDTLS_DIR names, or nothing.",
)

def _mbedtls_impl(module_ctx):
    mbedtls_dir(name = "mbedtls")
    return module_ctx.extension_metadata(reproducible = False)

mbedtls = module_extension(
    implementation = _mbedtls_impl,
    doc = "Makes @mbedtls. Use it in the root module: mbedtls = use_extension(\"//link/tests/security:mbedtls.bzl\", \"mbedtls\"); use_repo(mbedtls, \"mbedtls\").",
)
