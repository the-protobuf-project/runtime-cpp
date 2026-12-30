#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# Runs Doxygen on docs/Doxyfile with warnings as errors (runtime-cpp #33, Phase 2): every header and source of link, updates and firmware (tests left out), each function
# with its parameters and result, each field, enum value, macro and file-local name documented.
# Before Doxygen it checks two things that Doxygen does not see: every folder of a member that holds code is in the INPUT of the Doxyfile (a new one would be left out
# without a warning), and every @ingroup names a group that a groups.dox defines. The main page is the README; its links to files of the repository are made
# links to GitHub (in a copy, mainpage.md in the output folder), since the pages show only the code.
# Usage: tools/check_doxygen.sh [ROOT] [OUT], or tools/check_doxygen.sh --self-test [ROOT]  ROOT is the repository (default: this one) or a file of its root, such as MODULE.bazel (as check_layers.sh);
#        OUT is where the pages go (default: ROOT/build/docs; in a Bazel test, the test's own temporary folder).
#        TPP_DOXYGEN_OPTIONAL=1 passes, with a note, when Doxygen is not installed (the Bazel test on a machine without it); otherwise that fails.
set -euo pipefail

here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
doxygen=""
for d in "$(command -v doxygen || true)" /opt/homebrew/bin/doxygen /usr/local/bin/doxygen /usr/bin/doxygen; do
  if [ -n "$d" ] && [ -x "$d" ]; then doxygen="$d"; break; fi
done
if [ -z "$doxygen" ]; then
  if [ "${TPP_DOXYGEN_OPTIONAL:-0}" = 1 ]; then echo "SKIP: Doxygen is not installed"; exit 0; fi
  echo "FAIL: Doxygen is not installed (1.18 or later)"; exit 1
fi
if [ "${1:-}" = --self-test ]; then
  # A copy of the tree's checks on a small tree: it passes clean, and fails for an undocumented parameter, an unknown group and an include/ left out.
  work=$(mktemp -d)
  trap 'rm -rf "$work"' EXIT
  (cd "$work" && git init -q && mkdir -p docs a/include tools)
  src="${2:-$here/..}"
  if [ -f "$src" ]; then src="$(dirname "$(python3 -c 'import os,sys; print(os.path.realpath(sys.argv[1]))' "$src")")"; fi
  cp "$src/docs/Doxyfile" "$work/docs/Doxyfile"
  printf 'INPUT = a/groups.dox a/include\nINCLUDE_PATH = a/include\nIMAGE_PATH =\nEXAMPLE_PATH =\n' >> "$work/docs/Doxyfile"  # the last value of a tag is the one that holds
  printf '# A\n' > "$work/README.md"
  printf '/** @defgroup a A\n * The group. */\n' > "$work/a/groups.dox"
  good='/** @file a/include/a.h The header. @ingroup a */\n/** Adds. @param x a number @return x + 1 */\nint add(int x);\n'
  printf %b "$good" > "$work/a/include/a.h"
  bash "$0" "$work" "$work/out" > /dev/null || { echo "FAIL: self-test: a clean tree failed"; exit 1; }
  for bad in "a/include/a.h|${good/ @param x a number/}" "a/include/a.h|${good/@ingroup a/@ingroup b}" "b/include/b.h|/** @file b/include/b.h B. @ingroup a */\n"; do
    mkdir -p "$work/$(dirname "${bad%%|*}")"
    printf %b "${bad#*|}" > "$work/${bad%%|*}"
    if bash "$0" "$work" "$work/out" > /dev/null; then echo "FAIL: self-test: ${bad%%|*} as ${bad#*|} passed"; exit 1; fi
    printf %b "$good" > "$work/a/include/a.h"
    rm -rf "$work/b"
  done
  echo "PASS: self-test: a clean tree passes, and an undocumented parameter, an unknown group and an include/ left out each fail"
  exit 0
fi
root="${1:-${BUILD_WORKSPACE_DIRECTORY:-$(cd "$here/.." && pwd)}}"
if [ -f "$root" ]; then
  root="$(cd "$(dirname "$(python3 -c 'import os,sys; print(os.path.realpath(sys.argv[1]))' "$root")")" && pwd)"
fi
out="${2:-${TEST_TMPDIR:-$root/build}/docs}"
cd "$root"


# The INPUT of the Doxyfile: the words after the last "INPUT =" up to the next line without a backslash (the last value of a tag holds).
inputs="$(awk '/^INPUT[ \t]*=/ { on = 1; all = ""; sub(/^INPUT[ \t]*=/, "") } on { line = $0; more = sub(/\\[ \t]*$/, "", line); all = all " " line; if (!more) on = 0 } END { print all }' docs/Doxyfile | tr -s ' \t' '\n' | sed '/^$/d')"
fail=0
while read -r dir; do
  dir="${dir%/}"
  covered=0
  while read -r in; do
    case "$dir/" in "$in"/*) covered=1 ;; esac
  done <<< "$inputs"
  if [ "$covered" = 0 ]; then echo "FAIL: $dir holds code of a member and is not in the INPUT of docs/Doxyfile"; fail=1; fi
done < <(git ls-files --cached --others --exclude-standard '*.c' '*.h' '*.cc' '*.cpp' '*.hpp' | sed 's|/[^/]*$|/|' | sort -u |
  grep -vE '(^|/)(tests?|testing|examples|fuzz|golden|vectors|broker)/')

defined="$(git ls-files --cached --others --exclude-standard '*.dox' | xargs grep -ohE '@defgroup [A-Za-z0-9_]+' | awk '{ print $2 }' | sort -u)"
while read -r name; do
  if ! grep -qx "$name" <<< "$defined"; then
    echo "FAIL: @ingroup $name, and no groups.dox defines it: $(git ls-files --cached --others --exclude-standard '*.c' '*.h' '*.cc' '*.cpp' '*.hpp' | xargs grep -lE "@ingroup $name\b" | head -1)"
    fail=1
  fi
done < <(git ls-files --cached --others --exclude-standard '*.c' '*.h' '*.cc' '*.cpp' '*.hpp' '*.dox' | xargs grep -ohE '@ingroup [A-Za-z0-9_]+' | awk '{ print $2 }' | sort -u)
[ "$fail" = 0 ] || exit 1

mkdir -p "$out"
web="https://github.com/the-protobuf-project/runtime-cpp/blob/main"
sed -E "s#\]\(((docs|link|updates|firmware|tools)/[^)]*|LICENSE|MIGRATION\.md)\)#](${web}/\1)#g" README.md > "$out/mainpage.md"
log="$out/doxygen-warnings.log"
# Doxygen 1.18 can crash with a bus error when two run at once on this tree (seen with Bazel and ctest -j), so one runs at a time on the machine: an mkdir lock,
# taken over when it is older than 10 minutes. A run that a signal ends (a crash, not a warning) is run again, at most twice, and says so.
lock=/tmp/tpp-check-doxygen.lock
got=0
for _ in $(seq 1 600); do
  if mkdir "$lock" 2> /dev/null; then got=1; break; fi
  if [ -n "$(find "$lock" -maxdepth 0 -mmin +10 2> /dev/null)" ]; then rmdir "$lock" 2> /dev/null || true; fi
  sleep 0.5
done
[ "$got" = 1 ] || { echo "FAIL: another Doxygen held $lock for 5 minutes"; exit 1; }
trap 'rmdir "$lock" 2> /dev/null || true' EXIT
for try in 1 2 3; do
  rc=0
  { cat docs/Doxyfile; echo "OUTPUT_DIRECTORY = $out"; echo "WARN_LOGFILE = $log"; echo "INPUT += $out/mainpage.md"; echo "USE_MDFILE_AS_MAINPAGE = $out/mainpage.md"; } \
    | "$doxygen" - > "$out/doxygen.log" 2>&1 || rc=$?
  if [ "$rc" -le 128 ]; then break; fi
  echo "NOTE: Doxygen ended with signal $((rc - 128)) (try $try of 3)"
done
if [ "$rc" != 0 ]; then
  cat "$log" "$out/doxygen.log" | grep -E 'warning|error' | head -20
  echo "FAIL: Doxygen ended with $rc (all in $log)"; exit 1
fi
if [ -s "$log" ]; then head -20 "$log"; echo "FAIL: Doxygen warned (all in $log)"; exit 1; fi
echo "PASS: Doxygen $("$doxygen" --version | awk '{ print $1 }'), no warnings: $(find "$out/html" -name '*.html' | wc -l | tr -d ' ') pages in $out/html"
