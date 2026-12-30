# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
"""The Doxygen groups of the members, as docgen reads them.

A member (link, updates, firmware) has a groups.dox with one @defgroup per module. The group of the member itself (its name is the member's) may carry
two paragraphs that docgen uses: "@par CMake" (the targets a program links) and "@snippet PATH NAME" (the usage the README shows). The folder of a group is
the folder that holds the files whose @file block names it with @ingroup, tests left out.
"""

import os
import re
import subprocess
from dataclasses import dataclass, field

# A block of groups.dox: from "/**" to "*/".
_BLOCK = re.compile(r"/\*\*(.*?)\*/", re.S)
# A path of a test, a fuzz target, an example or a copy: not the home of a group.
_TEST = re.compile(r"(^|/)(tests?|testing|fuzz|examples|broker|vectors|golden)(/|$)|_test\.")


@dataclass
class Group:
    """One @defgroup: its name, title and first paragraph, its parent and the member it belongs to."""

    name: str
    title: str
    brief: str
    parent: str = ""
    member: str = ""
    cmake: list = field(default_factory=list)
    snippet: tuple = ()
    folder: str = ""
    depth: int = 0


def _lines(body):
    """The lines of a comment block, without the leading stars."""
    return [re.sub(r"^\s*\*?\s?", "", line).rstrip() for line in body.splitlines()]


def parse(text, member):
    """The groups that the text of a groups.dox defines, in their order there.

    Args:
        text: the content of the groups.dox
        member: the member it belongs to
    Returns:
        a list of Group
    """
    groups = []
    for body in _BLOCK.findall(text):
        lines = _lines(body)
        head = re.search(r"@defgroup\s+(\S+)\s+(.*)", lines[0] if lines else "")
        if not head:
            continue
        g = Group(name=head.group(1), title=head.group(2).strip(), brief="", member=member)
        brief, par = [], None
        for line in lines[1:]:
            if m := re.match(r"@ingroup\s+(\S+)", line):
                g.parent, par = m.group(1), None
            elif m := re.match(r"@snippet\s+(\S+)\s+(\S+)", line):
                g.snippet, par = (m.group(1), m.group(2)), None
            elif m := re.match(r"@par\s+(.*)", line):
                par = m.group(1).strip()
            elif par == "CMake" and line:
                g.cmake += [t.strip() for t in line.split(",") if t.strip()]
            elif par is None and line and not line.startswith("@") and not g.parent:
                brief.append(line)
        g.brief = " ".join(brief).strip()
        groups.append(g)
    depth = {g.name: g for g in groups}
    for g in groups:  # how far below the member's own group
        p, d = g.parent, 0
        while p in depth and d < 16:
            p, d = depth[p].parent, d + 1
        g.depth = d
    return groups


def tracked(root, patterns):
    """The files that git knows of under root (tracked and new), matching the patterns.

    Args:
        root: the repository
        patterns: git pathspecs, such as "*.md"
    Returns:
        the paths, relative to root, sorted
    """
    out = subprocess.run(["git", "ls-files", "--cached", "--others", "--exclude-standard", "--", *patterns],
                         cwd=root, check=True, capture_output=True, text=True).stdout
    return sorted(p for p in out.splitlines() if p and os.path.exists(os.path.join(root, p)))


def place(root, groups):
    """Sets the folder of each group: the deepest folder that holds every file outside the tests that names it.

    Args:
        root: the repository
        groups: the groups of every member
    """
    homes = {}
    for path in tracked(root, ["*.c", "*.h", "*.cc", "*.cpp", "*.hpp"]):
        if _TEST.search(path):
            continue
        with open(os.path.join(root, path), encoding="utf-8", errors="replace") as f:
            head = f.read(4096)
        for name in re.findall(r"@ingroup\s+(\w+)", head):
            homes.setdefault(name, []).append(os.path.dirname(path))
    for g in groups:
        dirs = homes.get(g.name)
        if dirs:
            g.folder = os.path.commonpath(dirs)
