# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
"""The generated parts of the READMEs: the members in the root README, the modules of a member in its own README."""

import os
import re

from snippets import fence

# The prefix of the Bazel module of each member (MODULE.bazel of the member): tpp_runtime_cc.link and the others.
BAZEL_PREFIX = "tpp_runtime_cc."
# The members from the bottom: an include only points down this list (tools/check_layers.sh).
LAYERS = ["link", "updates", "firmware"]


def version(root, member):
    """The version of the member's Bazel module, from its MODULE.bazel, else from the root's.

    Args:
        root: the repository
        member: the member
    Returns:
        the version, such as "0.1.0"
    """
    for path in (os.path.join(root, member, "MODULE.bazel"), os.path.join(root, "MODULE.bazel")):
        if os.path.isfile(path):
            with open(path, encoding="utf-8") as f:
                if m := re.search(r'module\([^)]*?version\s*=\s*"([^"]+)"', f.read(), re.S):
                    return m.group(1)
    return "0.0.0"


def _link(path, base):
    """A link to a folder of the repository, as seen from the folder of the page. @param path the folder @param base the folder of the page @return the Markdown link"""
    rel = os.path.relpath(path, base) if base else path
    return f"[`{path}`]({rel})"


def members_block(root, members, tops, groups):
    """The Modules part of the root README: a table of the members, then a box for each with how to add it and how it is used.

    Args:
        root: the repository
        members: the members, in layer order
        tops: the group of each member (the first of its groups.dox), by member
        groups: every group, by name
    Returns:
        the Markdown, between the markers
    """
    out = ["## Modules", "",
           "Each member is a Bazel module of its own (and a CMake folder): add the ones you use, and nothing else comes with them. The summaries are the",
           "members' own Doxygen groups (`groups.dox`), collected by `tools/docgen`; edit those, not this file.", "",
           "| Module | Bazel module | What it is for |", "| --- | --- | --- |"]
    for m in members:
        out.append(f"| [`{m}`]({m}) | `{BAZEL_PREFIX}{m}` | {tops[m].brief} |")
    out += ["", "## Package index", ""]
    for m in members:
        top = tops[m]
        mods = [g for g in groups.values() if g.member == m and g.name != top.name]
        out += ["<details>", f"<summary><b>{m}</b> ({len(mods)} modules)</summary>", "", "**Install** with Bazel, in `MODULE.bazel`:", "",
                "```starlark", f'bazel_dep(name = "{BAZEL_PREFIX}{m}", version = "{version(root, m)}")', "```", ""]
        if top.cmake:
            out += ["or with CMake, from a checkout beside your project:", "", "```cmake", f"add_subdirectory(../runtime-cpp/{m} runtime-cpp-{m})",
                    f"target_link_libraries(app PRIVATE {' '.join(top.cmake)})", "```", ""]
        if top.snippet:
            out += [f"**Usage**, from [`{top.snippet[0]}`]({top.snippet[0]}):", "", fence(root, *top.snippet).rstrip("\n"), ""]
        out += [f"Its modules, one line each: [{m}/README.md]({m}/README.md#modules).", "", "</details>", ""]
    return "\n".join(out).rstrip("\n") + "\n"


def groups_block(top, groups):
    """The Modules part of a member's README: one row per group, nested ones under their parent.

    Args:
        top: the group of the member
        groups: every group, by name
    Returns:
        the Markdown, between the markers
    """
    member = top.member
    out = ["## Modules", "",
           f"One row per Doxygen group of `{member}/groups.dox`, the folder its files are in, and what it is for; collected by `tools/docgen`.", "",
           "| Module | Folder | What it is for |", "| --- | --- | --- |"]
    for g in groups.values():
        if g.member != member or g.name == top.name:
            continue
        title = "&nbsp;&nbsp;" * max(g.depth - 1, 0) + g.title
        folder = _link(g.folder, member) if g.folder else ""
        out.append(f"| {title} | {folder} | {g.brief} |")
    return "\n".join(out) + "\n"
