#!/usr/bin/env bash
# Checks that the state of the C core stays inside the budget of spec.md section 13 on 32 bits. The
# _Static_assert lines of src/tpp/link/core/state.h fire when it does not, so this compiles state.h with
# "clang -target armv7m-none-eabi -fsyntax-only" for TPP_LINK_COUNTERS 0 and 1. A control then lowers the
# budgets in a copy and expects the compile to fail, so a passing run proves the assert is live.
# Usage: tools/check_state_size.sh      Set CLANG to use another compiler (default clang).
set -euo pipefail

root="${BUILD_WORKSPACE_DIRECTORY:-$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)}"
clang="${CLANG:-clang}"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

compile() { # SRC_ROOT COUNTERS
  printf '#include "tpp/link/core/state.h"\n' |
    "$clang" -target armv7m-none-eabi -ffreestanding -std=c11 -fsyntax-only -DTPP_LINK_COUNTERS="$2" -I "$1" -x c - 2>&1
}

status=0
for counters in 0 1; do
  if out=$(compile "$root/src" "$counters"); then
    echo "PASS: state inside the budget on 32 bits, TPP_LINK_COUNTERS $counters"
  else
    echo "FAIL: state over the budget, TPP_LINK_COUNTERS $counters"
    echo "$out"
    status=1
  fi
done

# Control: the same compile with smaller budgets must fail on the assert.
cp -R "$root/src" "$work/src"
state="$work/src/tpp/link/core/state.h"
sed -e 's/TPP_LINK_BUDGET = 512/TPP_LINK_BUDGET = 400/' -e 's/TPP_LINK_BUDGET_WITH_COUNTERS = 652/TPP_LINK_BUDGET_WITH_COUNTERS = 500/' \
  "$root/src/tpp/link/core/state.h" > "$state"
if cmp -s "$state" "$root/src/tpp/link/core/state.h"; then
  echo "FAIL: control could not lower the budgets in state.h (the enum changed; update this script)"
  exit 1
fi
for counters in 0 1; do
  out=$(compile "$work/src" "$counters" || true)
  if [[ "$out" == *"over the budget"* ]]; then
    echo "PASS: control with lower budgets fires the assert, TPP_LINK_COUNTERS $counters"
  else
    echo "FAIL: control did not fire the assert, TPP_LINK_COUNTERS $counters"
    status=1
  fi
done
exit "$status"
