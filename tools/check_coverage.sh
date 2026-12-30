#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0

# The line and branch coverage of a member's tests (docs/coding-standard.md), from the LCOV report that bazel coverage writes, against the floors of the
# member's checks.conf (COVERAGE_LINES and COVERAGE_BRANCHES, in percent, set from the number measured the day the floor was set, not guessed). Only the
# folders of COVERAGE_DIRS count (the library: not its tests, nor its fakes). It prints one line per folder and the total, and fails when the total of
# lines or of branches is under its floor.
# Usage: check_coverage.sh MEMBER REPORT      REPORT: bazel-out/_coverage/_coverage_report.dat of a run in MEMBER
#        check_coverage.sh --self-test        (a report over the floor passes, one under it fails, an empty one fails)
set -euo pipefail

root="${BUILD_WORKSPACE_DIRECTORY:-$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)}"

# report REPORT LINES BRANCHES DIRS...: the table, and exit 1 under a floor or with no line counted.
report() {
  local file=$1 lines=$2 branches=$3
  shift 3
  awk -v lf="$lines" -v bf="$branches" -v dirs="$*" '
    BEGIN { n = split(dirs, d, " "); for (i = 1; i <= n; i++) want[d[i]] = 1 }
    /^SF:/ { path = substr($0, 4); sub(/^\.\//, "", path); split(path, p, "/"); dir = p[1]; keep = (dir in want) }
    keep && /^LF:/ { L[dir] += substr($0, 4) }
    keep && /^LH:/ { LH[dir] += substr($0, 4) }
    keep && /^BRF:/ { B[dir] += substr($0, 5) }
    keep && /^BRH:/ { BH[dir] += substr($0, 5) }
    function pc(h, t) { return t ? sprintf("%5.1f%%", 100 * h / t) : "    -" }
    END {
      for (k in want) { tl += L[k]; th += LH[k]; tb += B[k]; tbh += BH[k] }
      for (i = 1; i <= n; i++) {
        k = d[i]; printf("%-10s lines %5d/%5d %s   branches %5d/%5d %s\n", k, LH[k], L[k], pc(LH[k], L[k]), BH[k], B[k], pc(BH[k], B[k]))
      }
      printf("%-10s lines %5d/%5d %s   branches %5d/%5d %s\n", "total", th, tl, pc(th, tl), tbh, tb, pc(tbh, tb))
      if (tl == 0) { print "FAIL: the report counts no line of " dirs; exit 1 }
      bad = 0
      if (100 * th / tl < lf) { printf("FAIL: line coverage %.2f%% is under the floor %s%%\n", 100 * th / tl, lf); bad = 1 }
      if (tb > 0 && 100 * tbh / tb < bf) { printf("FAIL: branch coverage %.2f%% is under the floor %s%%\n", 100 * tbh / tb, bf); bad = 1 }
      if (!bad) printf("PASS: lines %.1f%% (floor %s%%), branches %.1f%% (floor %s%%)\n", 100 * th / tl, lf, tb ? 100 * tbh / tb : 100, bf)
      exit bad
    }
  ' "$file"
}

if [ "${1:-}" = "--self-test" ]; then
  work=$(mktemp -d)
  trap 'rm -rf "$work"' EXIT
  printf 'SF:a/src/x.cpp\nLF:10\nLH:9\nBRF:4\nBRH:3\nend_of_record\nSF:tests/t.cpp\nLF:100\nLH:0\nend_of_record\n' > "$work/r"
  report "$work/r" 90 75 a > /dev/null || { echo "FAIL: self-test: a report at the floor failed"; exit 1; }
  if report "$work/r" 91 75 a > /dev/null; then echo "FAIL: self-test: lines under the floor passed"; exit 1; fi
  if report "$work/r" 90 76 a > /dev/null; then echo "FAIL: self-test: branches under the floor passed"; exit 1; fi
  if report /dev/null 0 0 a > /dev/null; then echo "FAIL: self-test: an empty report passed"; exit 1; fi
  echo "PASS: self-test: a report at its floors passes; lines or branches under a floor, or an empty report, fail; other folders do not count"
  exit 0
fi

member="${1:?usage: check_coverage.sh MEMBER REPORT | --self-test}"
file="${2:?usage: check_coverage.sh MEMBER REPORT}"
# shellcheck source=/dev/null
. "$root/$member/checks.conf"
[ -s "$file" ] || { echo "FAIL: no coverage report at $file"; exit 1; }
report "$file" "${COVERAGE_LINES:?COVERAGE_LINES is not set}" "${COVERAGE_BRANCHES:?COVERAGE_BRANCHES is not set}" "${COVERAGE_DIRS[@]}"
