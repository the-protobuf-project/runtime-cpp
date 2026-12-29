# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
"""Gives the tests of updates the vector files of the link repository: updates/vectors/*.vec of the module tpp_link (user.bazelrc: common --override_module=tpp_link=PATH, or the pinned commit).

The link repository exports no label for them (its updates/ package exports only the descriptor set), so this repository rule makes @updates_vectors with a symlink to each file and an
exports_files. Nothing is copied or downloaded. When the module has no such file (a pinned commit before the folder existed) AVAILABLE is False and the tests that read them are replaced
by one that says so (tests/defs.bzl).
"""

_FILES = ["manifest.vec", "journal.vec", "rollout.vec"]

def _impl(rctx):
    root = rctx.path(rctx.attr.anchor).dirname
    found = all([rctx.path(str(root) + "/updates/vectors/" + f).exists for f in _FILES])
    if found:
        for f in _FILES:
            rctx.symlink(str(root) + "/updates/vectors/" + f, f)
    rctx.file("BUILD.bazel", "exports_files(%s, visibility = [\"//visibility:public\"])\n" % repr(_FILES) if found else "")
    rctx.file("defs.bzl", "AVAILABLE = %s\n" % found)

updates_vectors = repository_rule(
    implementation = _impl,
    attrs = {"anchor": attr.label(default = "@tpp_link//:MODULE.bazel", allow_single_file = True)},
    doc = "The repository @updates_vectors: the vector files of updates/vectors in the module tpp_link, or nothing.",
)

def _ext(module_ctx):
    updates_vectors(name = "updates_vectors")
    return module_ctx.extension_metadata(reproducible = False)

vectors = module_extension(
    implementation = _ext,
    doc = "Makes @updates_vectors; use_extension(\"//updates/tests:vectors.bzl\", \"vectors\", dev_dependency = True).",
)
