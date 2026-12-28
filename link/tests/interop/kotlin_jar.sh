#!/usr/bin/env bash
# The check that a Kotlin jar of runtime-kotlin is built from the sources that are there now; sourced by run_cross.sh, run_starter_cross.sh and run_mixed.sh
# (the tests) and by build_kotlin_jars.sh (which writes the stamp). The jars are no input of Bazel. A check by time stamps was wrong in both directions: a
# build with a warm Bazel cache leaves the old time stamp on a jar that is right, and a copy that keeps time stamps hides a changed source. So the check is of content.
#
# The stamp of a jar is the file JAR.sources beside it: its first line is "digest D", D being the SHA-256 of the lines that follow; each of those lines is
# "SHA256 PATH" of one source file the jar is built from, PATH relative to the runtime-kotlin checkout (or "link-repo/..." in the link checkout), sorted by PATH.
# build_kotlin_jars.sh writes the stamp; a test lists the same files again, and the jar is fresh when the digests are equal. When they differ the first file that
# differs (changed, added or removed) is named. The kinds of jar and their source files are in kj_files.
# Needs: shasum (or the same command from coreutils: sha256sum is not needed), find, awk, sort, diff.

kj_dir=$(cd "$(dirname "$(realpath "${BASH_SOURCE[0]}")")" && pwd)
kj_builder=$kj_dir/build_kotlin_jars.sh

# The folder of the copies of the jars: TPP_KOTLIN_JARS, else the git-ignored .kotlin-jars of this repository.
kj_jars() { echo "${TPP_KOTLIN_JARS:-$(cd "$kj_dir/../../.." && pwd)/.kotlin-jars}"; }

# kj_files KIND ROOT LINK [CASE]: the source files of a jar, one per line. ROOT is the runtime-kotlin checkout, LINK the link checkout.
# KIND peer (link/tests/interop), starter (the starter host), host or device (the Kotlin side of the mixed test of CASE, a case of the plugin's tests/cases).
# The packages the peer is built from were obtained once, in runtime-kotlin, with
#   bazelisk query 'kind("source file", deps(//link/tests/interop:peer_deploy.jar))' --repo_env=ANDROID_HOME=... | grep '^//' | sed 's|:.*||' | sort -u
# A new dependency of a jar (another package in that list) MUST be added here, or a change in it will not make the jar count as stale.
kj_files() {
  local kind=$1 root=$2 link=$3 case_name=${4:-} p pkgs="link link/core link/drivers/udp" other main_prog
  case $kind in
    peer) pkgs="$pkgs link/tests/interop" ;;
    host) pkgs="$pkgs link/tests/cross"; other=DeviceMain.kt; main_prog=HostProgram.kt ;;
    device) pkgs="$pkgs link/tests/cross"; other=HostMain.kt; main_prog=DeviceProgram.kt ;;
  esac
  for p in $pkgs; do
    if [ "$kind" = host ] || [ "$kind" = device ]; then
      find "$root/$p/src/main" "$root/$p/src/$kind" -type f ! -name "$other" 2> /dev/null
    else
      find "$root/$p/src/main" -type f 2> /dev/null
    fi
    find "$root/$p" -maxdepth 1 -type f \( -name 'BUILD.bazel' -o -name '*.bzl' \) 2> /dev/null
  done
  [ -f "$root/MODULE.bazel" ] && echo "$root/MODULE.bazel"
  case $kind in
    starter)
      find "$root/link/examples/starter" -type f ! -name '*.md' 2> /dev/null
      find "$link/examples/starter" -type f \( -name '*.proto' -o -name link.yaml \) 2> /dev/null
      find "$link/plugin/tests/cases/starter/golden" -name '*.kt' 2> /dev/null ;;
    host | device)
      find "$root/link/tests/twoservices" -type f \( -name BUILD.bazel -o -path '*/src/one/*' -o -path '*/src/two/*' -o -name Case.kt -o -name "$main_prog" -o -name Script.kt \) 2> /dev/null
      for p in Codecs Messages Wire; do find "$root/link/tests/services/src/test" -name "$p.kt" 2> /dev/null; done
      find "$root/link/tests/services" -maxdepth 1 -name BUILD.bazel 2> /dev/null
      find "$link/plugin/tests/cases/$case_name/golden" -name '*.kt' 2> /dev/null ;;
  esac
  return 0
}

# kj_manifest ROOT LINK: reads file names on stdin, writes "SHA256 PATH" for each, PATH relative to ROOT (or link-repo/... below LINK), sorted by PATH.
kj_manifest() {
  local list
  list=$(cat)
  [ -n "$list" ] || return 0
  echo "$list" | tr '\n' '\0' | xargs -0 shasum -a 256 \
    | awk -v r="$1/" -v l="$2/" '{ p = substr($0, 67); if (index(p, r) == 1) p = substr(p, length(r) + 1); else if (index(p, l) == 1) p = "link-repo/" substr(p, length(l) + 1); print $1, p }' \
    | LC_ALL=C sort -k2,2
}

# kj_digest: the SHA-256 of what is on stdin.
kj_digest() { shasum -a 256 | cut -d' ' -f1; }

# kj_write_stamp JAR KIND ROOT LINK [CASE]: writes JAR.sources from the sources as they are now.
kj_write_stamp() {
  local body
  body=$(kj_files "$2" "$3" "$4" "${5:-}" | kj_manifest "$3" "$4")
  { echo "digest $(echo "$body" | kj_digest)"; echo "$body"; } > "$1.sources"
}

# kj_check JAR JAVA SKIP LABEL KIND ROOT LINK [CASE]: the three outcomes of the Kotlin jar tests. SKIP is 1 for the switch of the test (SKIPPED, exit 0,
# counts for nothing). A jar that is missing, or has no stamp, or whose stamp is not the digest of the sources now: TEST FAILED with the one command that builds
# it, exit 1. Fresh: returns 0 and the test goes on. Without any sources (ROOT is no folder with files): one NOTE line and returns 0.
kj_check() {
  local jar=$1 java=$2 skip=$3 label=$4 now stamp="$1.sources" build why
  build="$kj_builder $(dirname "$jar")"
  if [ ! -f "$jar" ] || [ -z "$java" ]; then
    if [ "$skip" = 1 ]; then echo "SKIPPED: the Kotlin $label is not there ($jar, java '$java'): this test ran nothing"; exit 0; fi
    echo "TEST FAILED: no Kotlin $label ($jar) or no java ('$java'). Build it: $build"
    exit 1
  fi
  now=""
  [ -d "$6" ] && now=$(kj_files "$5" "$6" "$7" "${8:-}" | kj_manifest "$6" "$7")
  if [ -z "$now" ]; then
    echo "NOTE: freshness of the Kotlin $label jar ($jar) was not checked: no Kotlin sources found (checkout next to this repository, or TPP_KOTLIN_SOURCES)"
    return 0
  fi
  if [ ! -f "$stamp" ]; then
    why="has no stamp of its sources ($stamp)"
  elif [ "$(head -n 1 "$stamp")" != "digest $(echo "$now" | kj_digest)" ]; then
    why="was built from other sources than those there now ($(diff <(tail -n +2 "$stamp") <(echo "$now") | awk '/^[<>]/ { print $3; exit }') differs)"
  else
    return 0
  fi
  if [ "$skip" = 1 ]; then echo "SKIPPED: the Kotlin $label jar ($jar) $why: this test ran nothing"; exit 0; fi
  echo "TEST FAILED: the Kotlin $label jar ($jar) $why. Build it again: $build"
  exit 1
}
