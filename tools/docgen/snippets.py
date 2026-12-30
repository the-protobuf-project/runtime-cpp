# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
"""Code snippets that come from files the build compiles, so a page never shows code that does not build.

A region of a source is the lines between two comment lines that hold its name in brackets, as Doxygen's @snippet reads them:

    //! [serve]
    ... the code ...
    //! [serve]

A Markdown file asks for one with a block that docgen fills:

    <!-- snippet: link/examples/thermometer/device.hpp serve -->
    <!-- /snippet -->
"""

import os
import re

# The fence language of a file, by its extension.
_LANG = {".c": "c", ".h": "c", ".cc": "cpp", ".cpp": "cpp", ".hpp": "cpp", ".bazel": "starlark", ".bzl": "starlark", ".txt": "cmake",
         ".cmake": "cmake", ".sh": "sh", ".yaml": "yaml", ".yml": "yaml", ".proto": "proto"}
# A block of a Markdown file that docgen fills: its opening line, what it holds, its closing line.
_BLOCK = re.compile(r"(<!-- snippet: (\S+) (\S+) -->\n)(.*?)(<!-- /snippet -->)", re.S)


class SnippetError(Exception):
    """A snippet that a page asks for and that cannot be found."""


def language(path):
    """The fence language of a file. @param path the file @return its language, or "" when unknown."""
    name = os.path.basename(path)
    if name == "CMakeLists.txt":
        return "cmake"
    return _LANG.get(os.path.splitext(name)[1], "")


def region(root, path, name):
    """The lines of a region of a file, without its marker lines and with their common indent taken off.

    Args:
        root: the repository
        path: the file, relative to root
        name: the name of the region
    Returns:
        the code, ending without a newline
    Raises:
        SnippetError: when the file or the region is missing, or the region is not closed
    """
    full = os.path.join(root, path)
    if not os.path.isfile(full):
        raise SnippetError(f"{path}: no such file")
    mark = f"[{name}]"
    inside, lines, found = False, [], 0
    with open(full, encoding="utf-8") as f:
        for line in f:
            stripped = line.strip()
            if mark in stripped and stripped.startswith(("//", "/*", "#")):
                found += 1
                inside = not inside
                continue
            if inside:
                lines.append(line.rstrip("\n").rstrip())
    if found == 0:
        raise SnippetError(f"{path}: no region [{name}]")
    if found % 2:
        raise SnippetError(f"{path}: region [{name}] is not closed")
    while lines and not lines[0]:
        lines.pop(0)
    while lines and not lines[-1]:
        lines.pop()
    indent = min((len(l) - len(l.lstrip()) for l in lines if l), default=0)
    return "\n".join(l[indent:] for l in lines)


def fence(root, path, name):
    """A region as a fenced code block. @param root the repository @param path the file @param name the region @return the Markdown, ending with a newline"""
    return f"```{language(path)}\n{region(root, path, name)}\n```\n"


def fill(root, text):
    """Fills every snippet block of a Markdown text with the code it names.

    Args:
        root: the repository
        text: the Markdown
    Returns:
        the text with each block's code as the build has it now
    """
    return _BLOCK.sub(lambda m: m.group(1) + fence(root, m.group(2), m.group(3)) + m.group(5), text)
