# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
"""Gives the builds of the nanopb adapter their nanopb: a folder on this machine that the user names. Nothing is downloaded and nothing is copied.

nanopb (zlib licence, https://github.com/nanopb/nanopb) is read from the folder that the repo environment variable TPP_NANOPB_DIR names, for example
"--repo_env=TPP_NANOPB_DIR=/path/to/nanopb" in user.bazelrc. The repository @nanopb that this extension makes holds symlinks to the seven files of
the library and a defs.bzl that says whether they were found. Without the variable the repository is empty, AVAILABLE is False and the adapter's targets
are skipped with a message (defs.bzl of this folder).
"""

_ENV = "TPP_NANOPB_DIR"
_FILES = ["pb.h", "pb_common.h", "pb_common.c", "pb_encode.h", "pb_encode.c", "pb_decode.h", "pb_decode.c"]

_BUILD = """load("@rules_cc//cc:defs.bzl", "cc_library")

package(default_visibility = ["//visibility:public"])

exports_files(%s)

# The headers of nanopb and their include directory; the three C files are compiled by the adapter's own BUILD file, with the flags of this repository.
cc_library(
    name = "headers",
    hdrs = %s,
    includes = ["."],
)
"""

def _nanopb_dir_impl(rctx):
    path = rctx.getenv(_ENV, "")
    found = False
    version = ""
    if path:
        missing = [f for f in _FILES if not rctx.path(path + "/" + f).exists]
        if missing:
            fail("%s=%s has no %s: it must be the folder of a nanopb 0.4 checkout (https://github.com/nanopb/nanopb)" % (_ENV, path, ", ".join(missing)))
        for f in _FILES:
            rctx.symlink(path + "/" + f, f)
        for line in rctx.read("pb.h").splitlines():
            if line.startswith("#define NANOPB_VERSION"):
                version = line.split('"')[1]
        if not version.startswith("nanopb-0.4"):
            fail("%s=%s is %s: the adapter is written for nanopb 0.4 (0.4.9.3 tested)" % (_ENV, path, version or "of an unknown version"))
        found = True
    hdrs = [f for f in _FILES if f.endswith(".h")]
    rctx.file("BUILD.bazel", (_BUILD % (repr(_FILES), repr(hdrs))) if found else "")
    rctx.file("defs.bzl", "AVAILABLE = %s\nVERSION = %s\n" % (found, repr(version)))

nanopb_dir = repository_rule(
    implementation = _nanopb_dir_impl,
    environ = [_ENV],
    doc = "The repository @nanopb: the files of the nanopb folder that TPP_NANOPB_DIR names, or nothing.",
)

def _nanopb_impl(module_ctx):
    nanopb_dir(name = "nanopb")
    return module_ctx.extension_metadata(reproducible = False)

nanopb = module_extension(
    implementation = _nanopb_impl,
    doc = "Makes @nanopb. Use it in the root module: nanopb = use_extension(\"//link/adapters/nanopb:nanopb.bzl\", \"nanopb\"); use_repo(nanopb, \"nanopb\").",
)
