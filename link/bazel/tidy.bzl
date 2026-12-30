# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
"""A clang-tidy aspect over the C and C++ sources of this repository.

Run it with: bazel build --config=tidy //... in a member's folder. The clang-tidy it runs is the label of //bazel:clang_tidy, which
common.bazelrc sets to the hermetic LLVM of the member that runs it (link's LLVM is a dev dependency, which another member cannot see).
A target tagged "no-tidy" is left out, with the reason beside the tag.
"""

load("@rules_cc//cc/common:cc_info.bzl", "CcInfo")
load("//bazel:language.bzl", "CXX_STD", "C_STD")

def _tidy_impl(target, ctx):
    """Runs clang-tidy on every C and C++ source of a cc rule in this repository."""
    if target.label.workspace_name or CcInfo not in target or not hasattr(ctx.rule.files, "srcs") or "no-tidy" in ctx.rule.attr.tags:
        return []

    # The target's own context, and those of its implementation_deps, which it compiles with but does not pass on (the private headers of cc.bzl).
    contexts = [target[CcInfo].compilation_context] + [
        d[CcInfo].compilation_context
        for d in getattr(ctx.rule.attr, "implementation_deps", [])
        if CcInfo in d
    ]
    include_flags = ["-iquote", "."]
    for cc in contexts:
        for d in cc.quote_includes.to_list():
            include_flags += ["-iquote", d]
        for d in cc.includes.to_list():
            include_flags += ["-I", d]
        for d in cc.system_includes.to_list():
            include_flags += ["-isystem", d]
        include_flags += ["-D" + d for d in cc.defines.to_list()]
    headers = depset(transitive = [cc.headers for cc in contexts])

    reports = []
    for src in ctx.rule.files.srcs:
        if not src.is_source:
            continue  # what a generator wrote is checked where the generator is
        if src.extension == "c":
            lang_flags = ["-x", "c", "-std=" + C_STD]
        elif src.extension in ["cc", "cpp"]:
            lang_flags = ["-x", "c++", "-std=" + CXX_STD, "-fno-exceptions", "-fno-rtti"]
        else:
            continue
        out = ctx.actions.declare_file("{}.{}.tidy".format(target.label.name, src.basename))
        args = ctx.actions.args()
        args.add_all([src.path, "--config-file=" + ctx.file._config.path, "--quiet", "--"])
        args.add_all(lang_flags + include_flags)
        ctx.actions.run_shell(
            inputs = depset([src, ctx.file._config], transitive = [headers]),
            outputs = [out],
            tools = [ctx.executable._tidy],
            arguments = [args],
            # The macOS SDK is found through xcrun; other hosts need no sysroot.
            command = 'SDK=$(xcrun --show-sdk-path 2>/dev/null || true); "' +
                      ctx.executable._tidy.path +
                      '" "$@" ${SDK:+-isysroot "$SDK"} && touch "' + out.path + '"',
            mnemonic = "ClangTidy",
            progress_message = "clang-tidy " + src.short_path,
        )
        reports.append(out)
    return [OutputGroupInfo(tidy = depset(reports))]

tidy_aspect = aspect(
    implementation = _tidy_impl,
    attr_aspects = ["deps", "implementation_deps"],
    attrs = {
        "_config": attr.label(default = Label("//:.clang-tidy"), allow_single_file = True),
        "_tidy": attr.label(
            default = Label("//bazel:clang_tidy"),
            executable = True,
            cfg = "exec",
        ),
    },
)
