# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
"""Gives the tests of updates the vector files of the link repository: updates/vectors/*.vec of the module tpp_link (user.bazelrc: common --override_module=tpp_link=PATH, or the pinned commit).

The link repository exports no label for them (its updates/ package exports only the descriptor set), so this repository rule makes @updates_vectors with a symlink to each file and an
exports_files. Nothing is copied or downloaded. When the module has no such file (a pinned commit before the folder existed) AVAILABLE is False and the tests that read them are replaced
by one that says so (tests/defs.bzl). The module of the link repository is named by an anchor tag that only this repository gives (a dev
usage): in a project that depends on tpp_runtime_cc.updates there is none, @updates_vectors is empty and the test packages still load.
"""

_FILES = ["manifest.vec", "journal.vec", "rollout.vec"]

def _impl(rctx):
    root = str(rctx.path(rctx.attr.anchor).dirname) if rctx.attr.anchor else ""
    found = bool(root) and all([rctx.path(root + "/updates/vectors/" + f).exists for f in _FILES])
    if found:
        for f in _FILES:
            rctx.symlink(root + "/updates/vectors/" + f, f)
    rctx.file("BUILD.bazel", "exports_files(%s, visibility = [\"//visibility:public\"])\n" % repr(_FILES) if found else "")
    rctx.file("defs.bzl", "AVAILABLE = %s\n" % found)

updates_vectors = repository_rule(
    implementation = _impl,
    attrs = {"anchor": attr.label(allow_single_file = True)},
    doc = "The repository @updates_vectors: the vector files of updates/vectors in the module tpp_link, or nothing.",
)

def _ext(module_ctx):
    anchors = [t.file for m in module_ctx.modules for t in m.tags.anchor]
    updates_vectors(name = "updates_vectors", anchor = anchors[0] if anchors else None)
    return module_ctx.extension_metadata(reproducible = False)

# A file of the root of the module tpp_link, whose updates/vectors the repository links to.
_anchor = tag_class(attrs = {"file": attr.label(allow_single_file = True)})

vectors = module_extension(
    implementation = _ext,
    tag_classes = {"anchor": _anchor},
    doc = "Makes @updates_vectors: with the anchor tag of a dev usage the vectors of tpp_link, else an empty repository (MODULE.bazel).",
)
