#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# Every hand-written C and C++ file is as clang-format writes it with the root .clang-format: a brace opens on the line of its function, if, for or
# while, and the closing brace stands on its own line; every if and loop has braces; an empty body stays {}, and a lambda that fits stays on its line.
# The READMEs follow, as their snippets come from the sources (tools/docgen).
# Not checked: what a generator writes (golden/, and a file that says GENERATED or DO NOT EDIT in its first ten lines).
# The clang-format is that of the pinned LLVM (llvm_version in link/MODULE.bazel): its major version must match, as each version writes a little
# differently. CI takes the hermetic one; locally, give CLANG_FORMAT, or have that version on PATH. Without it the check ends with 77, which CMake
# reports as skipped (and a CI step as failed).
# Usage: tools/check_format.sh [ROOT]          fails on a file that clang-format would change, and names it.
#        tools/check_format.sh --fix [ROOT]    formats those files in place.
#        tools/check_format.sh --self-test     a copy with a one-line body must fail, and --fix must make it pass.
# ROOT is the repository (default: this one). The files are git's: tracked and new ones.
set -euo pipefail

here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
fix=0
if [ "${1:-}" = --fix ]; then
  fix=1
  shift
fi

# The clang-format to use, after its version is checked against the pinned LLVM.
find_tool() {
  local tool="${CLANG_FORMAT:-clang-format}" want have
  want=$(sed -n 's/^ *llvm_version = "\([0-9]*\)\..*/\1/p' "$here/../link/MODULE.bazel")
  command -v "$tool" > /dev/null || {
    echo "SKIP: no $tool: give CLANG_FORMAT, the clang-format of LLVM $want" >&2
    exit 77
  }
  have=$("$tool" --version | sed -n 's/.*clang-format version \([0-9]*\)\..*/\1/p')
  [ "$have" = "$want" ] || {
    echo "SKIP: $tool is version $have; the pinned LLVM is $want (link/MODULE.bazel): give CLANG_FORMAT" >&2
    exit 77
  }
  echo "$tool"
}

if [ "${1:-}" = --self-test ]; then
  tool=$(find_tool)
  work=$(mktemp -d)
  trap 'rm -rf "$work"' EXIT
  (cd "$work" && git init -q)
  cp "$here/../.clang-format" "$work/"
  printf 'int one(int x) { return x; }\n' > "$work/a.c"
  printf '// GENERATED\nint two(int x) { return x; }\n' > "$work/b.h"
  printf 'struct c {\n  int *p;\n};\n' > "$work/c.h"
  if CLANG_FORMAT="$tool" bash "$0" "$work" > /dev/null; then
    echo "FAIL: self-test: a one-line body passed"
    exit 1
  fi
  CLANG_FORMAT="$tool" bash "$0" --fix "$work" > /dev/null || {
    echo "FAIL: self-test: --fix failed"
    exit 1
  }
  CLANG_FORMAT="$tool" bash "$0" "$work" > /dev/null || {
    echo "FAIL: self-test: what --fix wrote does not pass"
    exit 1
  }
  [ "$(sed -n 2p "$work/c.h")" = '    int *p;' ] || {
    echo "FAIL: self-test: a C header was not formatted as C"
    exit 1
  }
  [ "$(sed -n 2p "$work/a.c")" = '    return x;' ] || {
    echo "FAIL: self-test: --fix did not put the body on its own line"
    exit 1
  }
  [ "$(sed -n 2p "$work/b.h")" = 'int two(int x) { return x; }' ] || {
    echo "FAIL: self-test: a generated file was changed"
    exit 1
  }
  echo "PASS: self-test: a one-line body fails, --fix breaks it, and a generated file is left as it is"
  exit 0
fi

root="$(cd "${1:-$here/..}" && pwd)"
tool=$(find_tool)

# A .h is C++ when, outside // comments, it has namespace, class, template, using, a ::, a C++ standard header or gtest; else it is C, and
# clang-format, which takes every .h for C++, reads it from stdin under a .c name.
is_cpp_header() {
  sed -e 's://.*$::' "$1" | grep -E > /dev/null '^\s*(namespace|template|class|using)\b|::|#include <(c[a-z]+|array|vector|string|string_view|span|memory|functional|optional|utility|type_traits|atomic|limits|algorithm|chrono|new|initializer_list|tuple|variant|iostream|map|deque|thread|mutex)>|#include "gtest/'
}

files=()
c_headers=()
while IFS= read -r f; do
  case "$f" in
    golden/* | */golden/*) continue ;;
  esac
  top=$(head -10 "$root/$f")
  [[ "$top" =~ GENERATED|DO\ NOT\ EDIT ]] && continue
  if [[ "$f" == *.h ]] && ! is_cpp_header "$root/$f"; then
    c_headers+=("$f")
  else
    files+=("$f")
  fi
done < <(cd "$root" && git ls-files --cached --others --exclude-standard -- '*.c' '*.h' '*.cc' '*.cpp' '*.hpp' '*.inc' | sort -u)

bad=$(cd "$root" && printf '%s\0' "${files[@]}" | xargs -0 "$tool" --style=file --dry-run 2>&1 | sed -n 's/^\([^:]*\):[0-9]*:[0-9]*: warning: code should be clang-formatted.*/\1/p' | sort -u)
for f in "${c_headers[@]}"; do
  cmp -s <("$tool" --style=file --assume-filename="$root/${f%.h}.c" < "$root/$f") "$root/$f" || bad+=$'\n'"$f"
done
bad=$(sed '/^$/d' <<< "$bad")
count=$((${#files[@]} + ${#c_headers[@]}))
if [ "$fix" = 1 ]; then
  (cd "$root" && printf '%s\0' "${files[@]}" | xargs -0 "$tool" -i --style=file)
  for f in "${c_headers[@]}"; do
    out=$("$tool" --style=file --assume-filename="$root/${f%.h}.c" < "$root/$f")
    printf '%s\n' "$out" > "$root/$f"
  done
  echo "formatted $(sed '/^$/d' <<< "$bad" | wc -l | tr -d ' ') of $count files"
  exit 0
fi
if [ -n "$bad" ]; then
  while IFS= read -r f; do echo "not formatted: $f"; done <<< "$bad"
  echo "FAIL: $(wc -l <<< "$bad" | tr -d ' ') files are not as clang-format writes them: run tools/check_format.sh --fix"
  exit 1
fi
echo "PASS: $count C and C++ files are formatted (${#c_headers[@]} of them C headers)"
