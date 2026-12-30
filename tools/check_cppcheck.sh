#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0

# Static analysis with Cppcheck (docs/coding-standard.md) of the sources that a member names in its checks.conf (CPPCHECK_SOURCES, folders of the member),
# beside clang-tidy. A finding is a file and a check id. The member's baseline (CPPCHECK_BASELINE) holds the findings of the day the check was turned on, one
# line "count file id" each: the check fails when a file has more findings of an id than its baseline line gives (a new finding), and says when it has fewer
# (the baseline may go down: run with --update). The checks of CPPCHECK_OFF are switched off, each with its reason in checks.conf. A finding in a file of
# another member (a header of link, seen through an include) is counted and printed, and never fails: it goes to that member's own issue.
# Usage: check_cppcheck.sh MEMBER [--update]   (--update writes today's findings as the baseline)
#        check_cppcheck.sh --self-test         (a new finding fails, a known one passes, a finding of another member is only counted)
# Set CPPCHECK to use another binary. Exit 77 (skipped) without Cppcheck 2.
set -euo pipefail

root="${BUILD_WORKSPACE_DIRECTORY:-$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)}"
tool="${CPPCHECK:-cppcheck}"

if ! [[ "$("$tool" --version 2> /dev/null || true)" =~ ^Cppcheck\ 2\. ]]; then
  echo "SKIP: no Cppcheck 2 (set CPPCHECK, or install it: docs/coding-standard.md)"
  exit 77
fi

# compare BASELINE NOW OWN: prints the findings over the baseline and returns 1 when there is one; NOW is "count file id" lines, OWN the raw findings.
compare() {
  awk -v own="$3" '
    FNR == NR { if ($0 !~ /^#/ && NF == 3) base[$2 " " $3] = $1; next }
    {
      key = $2 " " $3
      if ($1 > base[key] + 0) { over[key] = $1 - base[key]; bad = 1 }
      else if ($1 < base[key] + 0) { down++ }
      seen[key] = 1
    }
    END {
      for (k in base) if (!(k in seen)) down++
      while ((getline line < own) > 0) {
        split(line, f, "|")
        if ((f[1] " " f[3]) in over) print "FAIL: " f[1] ":" f[2] ": " f[3] ": " f[4]
      }
      if (down > 0) print "note: " down " baseline lines are above today; run with --update to lower them"
      exit bad
    }
  ' "$1" "$2"
}

if [ "${1:-}" = "--self-test" ]; then
  work=$(mktemp -d)
  trap 'rm -rf "$work"' EXIT
  printf '# a baseline\n1 m/a.cpp shadowVariable\n' > "$work/base"
  printf 'm/a.cpp|3|shadowVariable|x\n' > "$work/own"
  printf '1 m/a.cpp shadowVariable\n' > "$work/now"
  compare "$work/base" "$work/now" "$work/own" > /dev/null || { echo "FAIL: self-test: a known finding failed"; exit 1; }
  printf 'm/a.cpp|3|shadowVariable|x\nm/a.cpp|9|uninitvar|y\n' > "$work/own"
  printf '1 m/a.cpp shadowVariable\n1 m/a.cpp uninitvar\n' > "$work/now"
  if compare "$work/base" "$work/now" "$work/own" > "$work/log"; then echo "FAIL: self-test: a new finding passed"; exit 1; fi
  grep -q '^FAIL: m/a.cpp:9: uninitvar' "$work/log" || { echo "FAIL: self-test: the new finding was not named"; exit 1; }
  printf '' > "$work/now"
  compare "$work/base" "$work/now" /dev/null > "$work/log" || true
  grep -q '^note: 1 baseline' "$work/log" || { echo "FAIL: self-test: a lower count was not noted"; exit 1; }
  echo "PASS: self-test: a known finding passes, a new one fails and is named, and a lower count is noted"
  exit 0
fi

member="${1:?usage: check_cppcheck.sh MEMBER [--update] | --self-test}"
update="${2:-}"
# shellcheck source=/dev/null
. "$root/$member/checks.conf"
base="$root/$member/${CPPCHECK_BASELINE:?CPPCHECK_BASELINE is not set in $member/checks.conf}"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

args=(-q -j "${JOBS:-8}" --cppcheck-build-dir="$work" --std=c++20 --language=c++ "--enable=warning,style,performance,portability" --inline-suppr
  --suppress=missingIncludeSystem --suppress=unmatchedSuppression --template='{file}|{line}|{id}|{message}')
for id in "${CPPCHECK_OFF[@]}"; do args+=(--suppress="$id"); done
for d in "${INCLUDE_DIRS[@]}"; do args+=(-I "$member/$d"); done
for d in "${USES_INCLUDES[@]}"; do args+=(-I "$d"); done
(cd "$root" && for d in "${CPPCHECK_SOURCES[@]}"; do find "$member/$d" \( -name '*.cpp' -o -name '*.cc' \) -print; done | sort) > "$work/files"
(cd "$root" && "$tool" "${args[@]}" --file-list="$work/files" 2> "$work/raw" > /dev/null) || true
# Only findings (four fields); a path is made relative to the repository.
awk -F'|' -v r="$root/" 'NF >= 4 { sub("^" r, "", $1); print $1 "|" $2 "|" $3 "|" $4 }' OFS='|' "$work/raw" | sort -u > "$work/all"
grep "^$member/" "$work/all" > "$work/own" || true
grep -v "^$member/" "$work/all" > "$work/other" || true
awk -F'|' '{ print $1 " " $3 }' "$work/own" | sort | uniq -c | awk '{ print $1, $2, $3 }' > "$work/now"
files=$(wc -l < "$work/files" | tr -d ' ')
own=$(wc -l < "$work/own" | tr -d ' ')
other=$(wc -l < "$work/other" | tr -d ' ')

if [ "$update" = "--update" ]; then
  { sed -n '1,/^# count file id$/p' "$base" 2> /dev/null || true; cat "$work/now"; } > "$work/new"
  mv "$work/new" "$base"
  echo "wrote $base: $own findings in $(wc -l < "$work/now" | tr -d ' ') lines"
  exit 0
fi
[ -f "$base" ] || { echo "FAIL: no baseline $base (run with --update once)"; exit 1; }
echo "$other findings in the files of other members (counted, not checked here)"
if compare "$base" "$work/now" "$work/own"; then
  echo "PASS: Cppcheck over $files files of $member: $own findings, none above the baseline"
else
  echo "FAIL: findings above the baseline of $member: fix them, or suppress one in place: its reason in a comment, then // cppcheck-suppress id"
  exit 1
fi
