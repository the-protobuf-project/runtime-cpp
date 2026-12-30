#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# Every file of the repository says who holds its copyright and under which licence (runtime-cpp #33, Phase 2b), in one of three ways:
#   - two lines at its top, "SPDX-FileCopyrightText: 2026 The Protobuf Project authors" and "SPDX-License-Identifier: Apache-2.0", in the comment of its
#     language (after a #! line; before the @file block of a C or C++ file);
#   - a path of REUSE.toml, for a file that cannot hold a comment (JSON, a version file, binary corpora, generated SVG and lock files) and for the generated
#     copies of golden/: a generator writes them, and the lines must come from the generator, not from a hand (docs/handoff-link.md);
#   - the short list EXEMPT below: the licence text itself, and patches of other projects' files, whose lines are those projects' (no file of another project
#     is in this repository; a vendored one would keep its own lines and never be labelled).
# Usage: tools/check_spdx.sh [ROOT]          fails on a file with none of them, and on a REUSE.toml path that matches no file.
#        tools/check_spdx.sh --fix [ROOT]    writes the two lines into each file that has none of them (and fails on a file whose kind it does not know).
#        tools/check_spdx.sh --self-test     a copy with an unlabelled file must fail, and --fix must make it pass.
# ROOT is the repository (default: this one) or a file of its root, such as MODULE.bazel (as check_layers.sh). The files are git's: tracked and new ones.
set -euo pipefail

holder="2026 The Protobuf Project authors"
licence="Apache-2.0"
EXEMPT=("LICENSE" "*/bazel/patches/*.patch")
here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

if [ "${1:-}" = --self-test ]; then
  work=$(mktemp -d)
  trap 'rm -rf "$work"' EXIT
  (cd "$work" && git init -q && mkdir -p a/golden)
  printf 'version = 1\n\n[[annotations]]\npath = ["**/golden/**"]\nSPDX-FileCopyrightText = "%s"\nSPDX-License-Identifier = "%s"\n' "$holder" "$licence" > "$work/REUSE.toml"
  printf '#!/bin/sh\necho hi\n' > "$work/a/run.sh"
  printf '/** @file a/x.c X. */\nint x;\n' > "$work/a/x.c"
  printf '# A\n' > "$work/a/README.md"
  printf 'made\n' > "$work/a/golden/x.golden"
  if bash "$0" "$work" > /dev/null; then echo "FAIL: self-test: unlabelled files passed"; exit 1; fi
  bash "$0" --fix "$work" > /dev/null || { echo "FAIL: self-test: --fix failed"; exit 1; }
  bash "$0" "$work" > /dev/null || { echo "FAIL: self-test: the files that --fix wrote do not pass"; exit 1; }
  [ "$(head -1 "$work/a/run.sh")" = '#!/bin/sh' ] || { echo "FAIL: self-test: --fix moved the #! line"; exit 1; }
  [ "$(sed -n 3p "$work/a/x.c")" = '/** @file a/x.c X. */' ] || { echo "FAIL: self-test: the lines are not before the @file block"; exit 1; }
  before="$(cat "$work/a/x.c")"
  bash "$0" --fix "$work" > /dev/null && [ "$(cat "$work/a/x.c")" = "$before" ] || { echo "FAIL: self-test: a second --fix changed a file"; exit 1; }
  printf 'version = 1\n\n[[annotations]]\npath = ["**/nothing/**"]\n' >> "$work/REUSE.toml"
  if bash "$0" "$work" > /dev/null; then echo "FAIL: self-test: a REUSE.toml path that matches nothing passed"; exit 1; fi
  echo "PASS: self-test: unlabelled files fail, --fix labels them once (after #!, before @file), and a REUSE.toml path that matches nothing fails"
  exit 0
fi

fix=0
if [ "${1:-}" = --fix ]; then fix=1; shift; fi
root="${1:-${BUILD_WORKSPACE_DIRECTORY:-$(cd "$here/.." && pwd)}}"
if [ -f "$root" ]; then
  root="$(cd "$(dirname "$(python3 -c 'import os,sys; print(os.path.realpath(sys.argv[1]))' "$root")")" && pwd)"
fi
cd "$root"

# The comment of a file's language: slash (//), hash (#), block (/* */), html (<!-- -->), or nothing when the kind is not known.
style() {
  case "$1" in
    *.c | *.h | *.cc | *.cpp | *.hpp | *.inc | *.rs | *.ts | *.proto | *.gatt | *.overlay | *.dox) echo slash ;;
    *.ld) echo block ;;
    *.md) echo html ;;
    *.sh | *.bash | *.py | *.bazel | *.bzl | *.cmake | */CMakeLists.txt | CMakeLists.txt | *.txt | *.yml | *.yaml | *.toml | *.conf | *.txtpb | *.options) echo hash ;;
    */Kconfig | Kconfig | *.projbuild | */sdkconfig.* | */.gitignore | .gitignore | .bazelrc | */.bazelrc | *.bazelrc | .bazelignore | .clang-tidy | */.clang-tidy | .clang-format | */.clang-format | */Doxyfile | */BUILD | BUILD) echo hash ;;
    *) echo "" ;;
  esac
}
lines() {
  case "$1" in
    slash) printf '// SPDX-FileCopyrightText: %s\n// SPDX-License-Identifier: %s\n' "$holder" "$licence" ;;
    hash) printf '# SPDX-FileCopyrightText: %s\n# SPDX-License-Identifier: %s\n' "$holder" "$licence" ;;
    block) printf '/* SPDX-FileCopyrightText: %s */\n/* SPDX-License-Identifier: %s */\n' "$holder" "$licence" ;;
    html) printf '<!-- SPDX-FileCopyrightText: %s -->\n<!-- SPDX-License-Identifier: %s -->\n' "$holder" "$licence" ;;
  esac
}

# The paths of REUSE.toml: every quoted string of a "path =" line or list. A ** matches across folders, as in REUSE; here a * does too.
reuse=()
if [ -f REUSE.toml ]; then
  while IFS= read -r p; do reuse+=("$p"); done < <(awk '/^path[ \t]*=/ { on = 1 } on { print } on && /\]|"[ \t]*$/ { if ($0 ~ /\]/ || $0 !~ /\[/) on = 0 }' REUSE.toml |
    grep -oE '"[^"]+"' | tr -d '"')
fi
matches() { # file pattern...
  local f="$1" p
  shift
  for p in "$@"; do
    # shellcheck disable=SC2053 # the pattern is a glob on purpose
    [[ "$f" == $p ]] && return 0
    # shellcheck disable=SC2053 # the same glob without its **/, for a file at the top
    [[ "$p" == '**/'* && "$f" == ${p#\*\*/} ]] && return 0
  done
  return 1
}

files=() unknown=() fixed=0 status=0
while IFS= read -r f; do [ -f "$f" ] && files+=("$f"); done < <(git ls-files --cached --others --exclude-standard | sort -u)
for f in "${files[@]}"; do
  if matches "$f" "${EXEMPT[@]}"; then continue; fi
  if [ "${#reuse[@]}" -gt 0 ] && matches "$f" "${reuse[@]}"; then continue; fi
  s="$(style "$f")"
  top="$(head -4 "$f")"
  if [ -n "$s" ] && grep -qF "SPDX-FileCopyrightText: $holder" <<< "$top" && grep -qF "SPDX-License-Identifier: $licence" <<< "$top"; then continue; fi
  if [ -z "$s" ]; then unknown+=("$f"); status=1; continue; fi
  if [ "$fix" = 1 ]; then
    tmp="$(mktemp)"
    if [[ "$top" == '#!'* ]]; then { head -1 "$f"; lines "$s"; tail -n +2 "$f"; } > "$tmp"; else { lines "$s"; cat "$f"; } > "$tmp"; fi
    cat "$tmp" > "$f" && rm "$tmp"
    fixed=$((fixed + 1))
  else
    echo "$f: no SPDX lines at its top, and no path of REUSE.toml"
    status=1
  fi
done
for f in ${unknown[@]+"${unknown[@]}"}; do echo "$f: a kind of file that check_spdx.sh does not know: give it a comment style here, or a path in REUSE.toml"; done
for p in ${reuse[@]+"${reuse[@]}"}; do
  hit=0
  for f in "${files[@]}"; do if matches "$f" "$p"; then hit=1; break; fi; done
  if [ "$hit" = 0 ]; then echo "REUSE.toml: the path $p matches no file"; status=1; fi
done
if [ "$fix" = 1 ]; then echo "wrote the SPDX lines into $fixed files"; fi
[ "$status" = 0 ] && [ "$fix" = 0 ] && echo "PASS: ${#files[@]} files: each has its SPDX lines, a path of REUSE.toml (${#reuse[@]} paths), or is exempt (${#EXEMPT[@]} patterns)"
exit "$status"
