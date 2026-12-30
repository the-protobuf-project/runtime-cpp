#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# Checks boards/esp32s3/arduino/libraries.txt: every line has a known form, every FROM names files that exist, no two files go to one place (also on a disk that does
# not tell upper from lower case), and no source of the builds for ESP-IDF is forgotten. Usage: manifest.sh REPOSITORY [MANIFEST], REPOSITORY a folder or a file of its root. Files of nanopb are not looked for.
set -euo pipefail
shopt -s nullglob
root_dir="$1"
if [ -f "$root_dir" ]; then # a file of the root, such as MODULE.bazel in the runfiles of the Bazel test: the real repository is behind its link
  while [ -L "$root_dir" ]; do
    dir=$(cd "$(dirname "$root_dir")" && pwd); root_dir=$(readlink "$root_dir")
    case "$root_dir" in /*) ;; *) root_dir="$dir/$root_dir" ;; esac
  done
  root_dir=$(cd "$(dirname "$root_dir")" && pwd -P)
  [ -d "$root_dir/firmware" ] || root_dir=$(cd "$root_dir/.." && pwd -P) # the MODULE.bazel of a member (firmware/): the repository is the folder above
fi
manifest="${2:-$root_dir/firmware/boards/esp32s3/arduino/libraries.txt}"
work="$(mktemp -d)"
trap 'rm -rf "$work"' EXIT
: >"$work/from"
: >"$work/to"
bad=0
fail() {
  echo "$(basename "$manifest"):$1: $2" >&2
  bad=1
}

library="" root="" number=0 stacks=0
while IFS= read -r line || [ -n "$line" ]; do
  number=$((number + 1))
  read -r -a w <<<"${line%%#*}" || true
  n=${#w[@]}
  [ "$n" -gt 0 ] || continue
  case "${w[0]}" in
    library)
      { [ "$n" -eq 2 ] && [[ "${w[1]}" =~ ^[A-Za-z0-9_]+$ ]]; } || { fail $number "library NAME"; continue; }
      grep -qx "${w[1]}" "$work/libraries" 2>/dev/null && fail $number "library ${w[1]} twice"
      echo "${w[1]}" >>"$work/libraries"
      library="${w[1]}" root=runtime
      ;;
    root)
      { [ "$n" -eq 2 ] && [[ "${w[1]}" =~ ^(runtime|nanopb)$ ]] && [ -n "$library" ]; } || fail $number "root runtime or root nanopb, inside a library"
      root="${w[1]:-}"
      ;;
    copy)
      { [ "$n" -eq 3 ] && [ -n "$library" ]; } || { fail $number "copy FROM TO, inside a library"; continue; }
      from="${w[1]}" to="${w[2]}"
      case "/$from/$to/" in */../* | //* ) fail $number "a path that is absolute or has .."; continue ;; esac
      [ "${to#/}" = "$to" ] || { fail $number "an absolute path"; continue; }
      files=()
      case "$from" in
        */\*.c | */\*.cpp | */\*.h | */\*.hpp)
          [ "${to%/}" != "$to" ] || fail $number "a pattern needs a folder that ends in /"
          files=("$root_dir/${from%/*}"/*."${from##*.}")
          ;;
        *[\*\?\[]* | */) fail $number "only /*.c, /*.cpp, /*.h and /*.hpp are patterns" ;;
        *)
          [ "${to%/}" = "$to" ] || fail $number "one file needs a name, not a folder"
          if [ "$root" = nanopb ]; then
            files=("$from")
          elif [ -f "$root_dir/$from" ]; then
            files=("$root_dir/$from")
          fi
          ;;
      esac
      [ ${#files[@]} -gt 0 ] || fail $number "$from matches nothing"
      for f in ${files[@]+"${files[@]}"}; do
        case "$to" in */) target="$library/$to$(basename "$f")" ;; *) target="$library/$to" ;; esac
        echo "$target" | tr '[:upper:]' '[:lower:]' >>"$work/to"
        [ "$root" = nanopb ] || echo "${f#"$root_dir"/}" >>"$work/from"
      done
      ;;
    flag) { [ "$n" -eq 2 ] && [[ "${w[1]}" == -* ]]; } || fail $number "flag and one word that starts with -" ;;
    board) { [ "$n" -eq 2 ] && [[ "${w[1]}" =~ ^[A-Za-z0-9_]+=[A-Za-z0-9_]+$ ]]; } || fail $number "board KEY=VALUE" ;;
    stack)
      { [ "$n" -eq 2 ] && [[ "${w[1]}" =~ ^[0-9]+$ ]] && [ "${w[1]}" -ge 6144 ]; } || fail $number "stack BYTES, at least the 6144 of examples/blink/esp-idf"
      stacks=$((stacks + 1))
      ;;
    *) fail $number "unknown word ${w[0]}" ;;
  esac
done <"$manifest"
[ "$stacks" -eq 1 ] || fail $number "one stack line"

twice="$(sort "$work/to" | uniq -d)"
[ -z "$twice" ] || fail 0 "two files for: $twice"

# The sources of the firmware library: the src/ of every module that firmware/modules.cmake lists.
fw_src=""
for m in $(sed -nE 's/^set\(TPP_FW_MODULES (.*)\)$/\1/p' "$root_dir/firmware/modules.cmake"); do
  [ ! -d "$root_dir/firmware/$m/src" ] || fw_src="$fw_src firmware/$m/src"
done
[ -n "$fw_src" ] || fail 0 "cannot read the modules of firmware/modules.cmake"

# The sources that the ESP-IDF component of Link names, and its patterns.
idf="$root_dir/link/platforms/boards/esp32s3/tpp_link/CMakeLists.txt"
wanted="$(sed -E 's/#.*//' "$idf" | grep -oE '\$\{tpp_(link_dir|platforms)\}/[a-z0-9_/-]+\.c\b' | sed -e 's|${tpp_link_dir}|link|' -e 's|${tpp_platforms}|link/platforms|')"
[ "$(echo "$wanted" | wc -l)" -ge 10 ] || fail 0 "cannot read the sources of $idf"
wanted="$wanted link/platforms/os/freertos/os.c $(cd "$root_dir" && find link/src/tpp $fw_src firmware/device/src firmware/hw/arduino -not -path '*/tests/*' \( -name '*.c' -o -name '*.cpp' \))"
for f in "$root_dir"/firmware/hw/esp-idf/*.c; do
  case "$(basename "$f")" in
    pins.c | watch.c | analog.c | pwm.c) grep -qx "${f#"$root_dir"/}" "$work/from" && fail 0 "$f and hw/arduino both" ;;
    *) wanted="$wanted ${f#"$root_dir"/}" ;;
  esac
done
for f in $wanted; do
  grep -qx "$f" "$work/from" || fail 0 "$f is in no library"
done
[ "$bad" -eq 0 ] && echo "manifest: $(wc -l <"$work/to" | tr -d ' ') files, good"
exit "$bad"
