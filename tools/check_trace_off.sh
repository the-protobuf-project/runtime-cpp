#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# Proves that an option that is OFF costs nothing: every C file of the core, compiled with the option at its default (off), gives an object file BYTE FOR BYTE the same as the one of
# the parent commit (TRACE_BASE of MEMBER/checks.conf, or the second argument), compared file by file with cmp, in two build configurations (the defaults, and counters, streaming,
# calls and stream off with security on). A control compiles the new tree with the option ON and expects at least one object to differ, so a passing run proves the comparison is live.
# The one number that the option's commit changes in every file that writes it, the ABI version of codes.h (TPP_LINK_ABI_VERSION), is set in the copy of the old tree to the new
# value, so that only the option is compared; the script says so. A file that exists only in the new tree (the trace code) must have no instruction and no data.
# Without BASE_COMMIT, and with TRACE_SYMBOLS in checks.conf, the lasting mode below runs instead: it holds when code moves between files, which the comparison does not.
# Usage: tools/check_trace_off.sh MEMBER [BASE_COMMIT]      Set CLANG to use another compiler (default clang), NM another nm. A BASE_COMMIT needs the history that holds it.
set -euo pipefail

member="${1:?usage: check_trace_off.sh MEMBER [BASE_COMMIT]}"
root="${BUILD_WORKSPACE_DIRECTORY:-$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)}"
# shellcheck source=/dev/null
. "$root/$member/checks.conf"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT

# The lasting mode: with the option off, in the two configurations, no object of the core defines or calls a symbol that TRACE_SYMBOLS
# matches, and each file of TRACE_FILES compiles to no instruction and no data. The control: with the option on, the symbols are there,
# each such file has code, and every file compiles without a warning in four configurations.
if [ -z "${2:-}" ] && [ -n "${TRACE_SYMBOLS:-}" ]; then
  option="${TRACE_OPTION:?TRACE_OPTION is not set in checks.conf}"
  clang="${CLANG:-clang}"
  nm="${NM:-$(command -v llvm-nm || command -v nm)}"
  includes=()
  for dir in "${CORE_INCLUDES[@]}"; do includes+=(-I "$dir"); done
  status=0
  # objs DEFS OUT [extra args]: every .c of CORE_SRC compiled into OUT; returns 1 when a file does not compile.
  objs() {
    local defs=$1 out=$2 file failed=0
    shift 2
    mkdir -p "$out"
    while IFS= read -r file; do
      # shellcheck disable=SC2086
      (cd "$root" && "$clang" -target armv7m-none-eabi -ffreestanding -std=c11 -Os -g0 -c $defs "$@" "${includes[@]}" "$file" \
        -o "$out/$(echo "$file" | tr / _).o") || failed=1
    done < <(cd "$root" && find "$CORE_SRC" -name '*.c' | sort)
    return "$failed"
  }
  # traced OUT: each object of OUT that defines or calls a symbol of TRACE_SYMBOLS, with the symbols.
  traced() {
    local o
    for o in "$1"/*.o; do
      "$nm" -P "$o" | awk -v re="$TRACE_SYMBOLS" -v f="$(basename "$o")" '$1 ~ re { print f ": " $1 }'
    done
  }
  # code FILE DEFS: the instructions and data of FILE (the lines of its assembly that are no directive, comment or blank).
  code() {
    # shellcheck disable=SC2086
    (cd "$root" && "$clang" -target armv7m-none-eabi -ffreestanding -std=c11 -Os -g0 -S $2 "${includes[@]}" "$1" -o -) |
      grep -v -e '^[[:space:]]*\.' -e '^[[:space:]]*@' -e '^[[:space:]]*$' || true
  }
  for f in $(cd "$root" && find "$CORE_SRC" -name '*trace*.c' | sort); do
    case " ${TRACE_FILES[*]} " in *" $f "*) ;; *) echo "FAIL: $f is not in TRACE_FILES of $member/checks.conf"; status=1 ;; esac
  done
  for cfg in "defaults|" "reduced|-DTPP_LINK_COUNTERS=0 -DTPP_LINK_STREAMING=0 -DTPP_LINK_SECURITY=1"; do
    label=${cfg%%|*}
    defs=${cfg#*|}
    if ! objs "$defs" "$work/off-$label"; then echo "FAIL ($label): a file does not compile with $option off" && status=1; fi
    hits=$(traced "$work/off-$label")
    if [ -n "$hits" ]; then
      echo "FAIL ($label): with $option off, objects define or call trace symbols:" && echo "$hits"
      status=1
    fi
    for f in "${TRACE_FILES[@]}"; do
      if [ -n "$(code "$f" "$defs")" ]; then echo "FAIL ($label): $f has code or data with $option off" && status=1; fi
    done
    echo "($label) $(find "$work/off-$label" -name '*.o' | wc -l | tr -d ' ') objects with $option off: no trace symbol; ${#TRACE_FILES[@]} trace files empty"
  done
  for cfg in "defaults|" "reduced|-DTPP_LINK_COUNTERS=0 -DTPP_LINK_STREAMING=0 -DTPP_LINK_SECURITY=1" \
    "no calls|-DTPP_LINK_CALLS=0 -DTPP_LINK_STREAMING=0" "no stream binding|-DTPP_LINK_STREAM=0"; do
    if ! objs "-D$option=1 ${cfg#*|}" "$work/w" -Wall -Wextra -Werror; then
      echo "FAIL (${cfg%%|*}): a file does not compile cleanly with $option on"
      status=1
    fi
  done
  objs "-D$option=1" "$work/on" || status=1
  on=$(traced "$work/on" | wc -l | tr -d ' ')
  empty=0
  for f in "${TRACE_FILES[@]}"; do [ -n "$(code "$f" "-D$option=1")" ] || empty=$((empty + 1)); done
  if [ "$on" -eq 0 ] || [ "$empty" -ne 0 ]; then
    echo "FAIL: the control found $on trace symbols and $empty empty trace files with $option on (the check is not live)"
    status=1
  else
    echo "control: with $option on, $on uses of trace symbols, and every trace file has code"
  fi
  if [ "$status" -eq 0 ]; then echo "PASS: with $option off, the core has no trace symbol and the trace files hold nothing"; fi
  exit "$status"
fi

base="${2:-${TRACE_BASE:?give BASE_COMMIT, or TRACE_SYMBOLS in checks.conf}}"
option="${TRACE_OPTION:?TRACE_OPTION is not set in checks.conf}"
clang="${CLANG:-clang}"

if ! git -C "$root" cat-file -e "$base^{commit}" 2> /dev/null; then
  echo "FAIL: the commit $base is not in this clone (fetch the history, or give the parent commit as the second argument)"
  exit 1
fi
mkdir -p "$work/old" "$work/new"
(cd "$root" && git archive "$base" "$member/include" "$member/src") | tar -x -C "$work/old"
mkdir -p "$work/new/$member"
cp -R "$root/$member/include" "$root/$member/src" "$work/new/$member/"
# A file that moved since the base (the same name in another folder, docs/layout.md) is compiled in the copy of the new tree under its old path: the object holds the file
# name, so only the code is compared. The core includes its headers from its include roots, never beside the file, so the move changes nothing else.
moved=()
while IFS= read -r f; do moved+=("$f"); done < <(cd "$work/new" && find "$CORE_SRC" -name '*.c' | sort)
for f in "${moved[@]}"; do
  was=$(cd "$work/old" && find "$CORE_SRC" -name "$(basename "$f")" | head -n 1)
  if [ -n "$was" ] && [ "$was" != "$f" ]; then mkdir -p "$work/new/$(dirname "$was")" && mv "$work/new/$f" "$work/new/$was"; fi
done

abi() { sed -n 's/^#define TPP_LINK_ABI_VERSION \(0x[0-9a-fA-F]*u\).*/\1/p' "$1/$member/include/tpp/link/codes.h"; }
old_abi=$(abi "$work/old")
new_abi=$(abi "$work/new")
if [ "$old_abi" != "$new_abi" ]; then
  sed -i.bak "s/^#define TPP_LINK_ABI_VERSION $old_abi/#define TPP_LINK_ABI_VERSION $new_abi/" "$work/old/$member/include/tpp/link/codes.h"
  rm -f "$work/old/$member/include/tpp/link/codes.h.bak"
  echo "note: the ABI version is $new_abi in the new tree and $old_abi in the old one; the old copy is set to $new_abi for this comparison (it is a constant that every file writing abi_version holds)"
fi

includes=()
for dir in "${CORE_INCLUDES[@]}"; do includes+=(-I "$dir"); done

# compile TREE CONFIG_DEFS OUTDIR [extra args]: every .c under CORE_SRC, compiled from the root of TREE with the same relative paths in both trees (the object holds the file name).
compile() {
  local tree=$1 defs=$2 out=$3 file failed=0
  shift 3
  mkdir -p "$out"
  while IFS= read -r file; do
    # shellcheck disable=SC2086
    (cd "$tree" && "$clang" -target armv7m-none-eabi -ffreestanding -std=c11 -Os -g0 -c $defs "$@" "${includes[@]}" "$file" -o "$out/$(echo "$file" | tr / _).o") || failed=1
    echo "$(echo "$file" | tr / _).o $file" >> "$out/map"
  done < <(cd "$tree" && find "$CORE_SRC" -name '*.c' | sort)
  return "$failed"
}

status=0
total=0
for cfg in "defaults|" "reduced|-DTPP_LINK_COUNTERS=0 -DTPP_LINK_STREAMING=0 -DTPP_LINK_SECURITY=1"; do
  label=${cfg%%|*}
  defs=${cfg#*|}
  compile "$work/old" "$defs" "$work/o-$label"
  compile "$work/new" "$defs" "$work/n-$label"
  same=0
  changed_source=0
  for obj in "$work/o-$label"/*.o; do
    name=$(basename "$obj")
      if ! cmp -s "$obj" "$work/n-$label/$name"; then
      echo "FAIL ($label): $name differs from the object of $base with $option off"
      status=1
    else
      same=$((same + 1))
      # the source file that changed and still gives the same object (a site compiled out): counted
      orig=$(awk -v n="$name" '$1 == n { print $2 }' "$work/o-$label/map")
      if [ -n "$orig" ] && ! cmp -s "$work/old/$orig" "$work/new/$orig"; then changed_source=$((changed_source + 1)); fi
    fi
  done
  total=$((total + same))
  echo "($label) $same objects identical to $base, $changed_source of them from a source file that changed"
  # the files that exist only in the new tree
  for obj in "$work/n-$label"/*.o; do
    name=$(basename "$obj")
    [ -e "$work/o-$label/$name" ] && continue
    asm="$work/new-$label-$name.s"
    orig=$(awk -v n="$name" '$1 == n { print $2 }' "$work/n-$label/map")
    # shellcheck disable=SC2086
    (cd "$work/new" && "$clang" -target armv7m-none-eabi -ffreestanding -std=c11 -Os -g0 -S $defs "${includes[@]}" "$orig" -o "$asm")
    if [ -n "$(grep -v -e '^[[:space:]]*\.' -e '^[[:space:]]*@' -e '^[[:space:]]*$' "$asm" || true)" ]; then
      echo "FAIL ($label): $orig, new, has code or data with $option off"
      status=1
    else
      echo "($label) $orig is new and holds no instruction and no data"
    fi
  done
done

# the control: with the option on, the objects must differ, and the files must compile without a warning in each configuration
for cfg in "defaults|" "reduced|-DTPP_LINK_COUNTERS=0 -DTPP_LINK_STREAMING=0 -DTPP_LINK_SECURITY=1" "no calls|-DTPP_LINK_CALLS=0 -DTPP_LINK_STREAMING=0" "no stream binding|-DTPP_LINK_STREAM=0"; do
  if ! compile "$work/new" "-D$option=1 ${cfg#*|}" "$work/w" -Wall -Wextra -Werror; then
    echo "FAIL (${cfg%%|*}): a file does not compile cleanly with $option on"
    status=1
  fi
done
compile "$work/new" "-D$option=1" "$work/on"
differs=0
for obj in "$work/on"/*.o; do
  cmp -s "$obj" "$work/o-defaults/$(basename "$obj")" 2> /dev/null || differs=$((differs + 1))
done
if [ "$differs" -eq 0 ]; then
  echo "FAIL: the control found no object that differs with $option on (the comparison is not live)"
  status=1
else
  echo "control: with $option on, $differs objects differ from those of $base"
fi
if [ "$status" -eq 0 ]; then
  echo "PASS: with $option off, $total objects (two configurations) are byte for byte those of $base"
fi
exit "$status"
