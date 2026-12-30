#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
"""The tests of docgen: a region is cut out as written, a snippet block is filled, a missing region fails, and groups.dox is read as Doxygen reads it."""

import os
import sys
import tempfile
import unittest

sys.dont_write_bytecode = True  # no __pycache__ beside the sources
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import groups  # noqa: E402
import snippets  # noqa: E402

# A source with two regions: one indented, one in C comments.
_SOURCE = """int a;
  //! [inner]
  int b;
    int c;
  //! [inner]
/* [c] */
int d;
/* [c] */
"""


class Snippets(unittest.TestCase):
    """The regions of a file, and the blocks of a page that name them."""

    def setUp(self):
        """A repository in a temporary folder, with one source."""
        self.root = tempfile.mkdtemp()
        with open(os.path.join(self.root, "a.cc"), "w", encoding="utf-8") as f:
            f.write(_SOURCE)

    def test_a_region_loses_its_markers_and_its_common_indent(self):
        """The marker lines go, and so does the indent that every line has."""
        self.assertEqual(snippets.region(self.root, "a.cc", "inner"), "int b;\n  int c;")
        self.assertEqual(snippets.region(self.root, "a.cc", "c"), "int d;")

    def test_a_block_is_filled_and_filling_again_changes_nothing(self):
        """A block gets the fenced code, and a second fill gives the same text."""
        page = "x\n<!-- snippet: a.cc inner -->\nold\n<!-- /snippet -->\ny\n"
        once = snippets.fill(self.root, page)
        self.assertEqual(once, "x\n<!-- snippet: a.cc inner -->\n```cpp\nint b;\n  int c;\n```\n<!-- /snippet -->\ny\n")
        self.assertEqual(snippets.fill(self.root, once), once)

    def test_a_missing_region_or_file_fails(self):
        """A page that names what does not exist is an error, never an empty block."""
        with self.assertRaises(snippets.SnippetError):
            snippets.region(self.root, "a.cc", "nowhere")
        with self.assertRaises(snippets.SnippetError):
            snippets.region(self.root, "b.cc", "inner")


class Groups(unittest.TestCase):
    """The groups of a groups.dox."""

    def test_the_brief_the_paragraphs_and_the_depth(self):
        """The first paragraph is the brief; CMake and the snippet are read; a child knows how deep it is."""
        text = """/** @defgroup m M
 * What m is for,
 * on two lines.
 * @par CMake
 * tpp::m, tpp::m_cpp
 * @par Usage
 * Words that are not the brief.
 * @snippet a.cc inner */
/** @defgroup m_a A
 * The part a.
 * @ingroup m */
/** @defgroup m_b B
 * The part b, in a.
 * @ingroup m_a */"""
        found = groups.parse(text, "m")
        self.assertEqual([g.name for g in found], ["m", "m_a", "m_b"])
        self.assertEqual(found[0].brief, "What m is for, on two lines.")
        self.assertEqual(found[0].cmake, ["tpp::m", "tpp::m_cpp"])
        self.assertEqual(found[0].snippet, ("a.cc", "inner"))
        self.assertEqual([g.depth for g in found], [0, 1, 2])
        self.assertEqual(found[2].brief, "The part b, in a.")


if __name__ == "__main__":
    unittest.main()
