#!/usr/bin/env bash
# Builds the Kotlin jars that the cross tests use, in runtime-kotlin, copies them into one folder of this repository and writes beside each a stamp with the
# digest of the Kotlin sources it was built from (kotlin_jar.sh). The tests (run_cross.sh, run_starter_cross.sh, run_mixed.sh) compute that digest again and
# compare, so a jar that Bazel found up to date, or one built a minute ago, is fresh exactly when its sources are the ones there now.
# Usage: build_kotlin_jars.sh [OUT_DIR]     OUT_DIR is TPP_KOTLIN_JARS, else the git-ignored .kotlin-jars at the root of this repository.
# Environment: TPP_KOTLIN_SOURCES (the runtime-kotlin checkout, default the folder next to this repository), BAZEL (default bazelisk),
#              ANDROID_HOME (default the Homebrew command line tools). The checkout is only built in, never changed.
# The jars: peer_deploy.jar (interop tests), host_deploy.jar (starter), and host_one, host_two, device_one, device_two (the mixed tests of services_cross).
set -eu
here=$(cd "$(dirname "$(realpath "$0")")" && pwd)
# shellcheck source=/dev/null
. "$here/kotlin_jar.sh"
root=${TPP_KOTLIN_SOURCES-$here/../../../../runtime-kotlin}
link=$(cd "$here/../../../../link" 2> /dev/null && pwd || echo "$here/../../../../link")
out=${1:-$(kj_jars)}
bazel=${BAZEL:-bazelisk}
[ -d "$root" ] || { echo "no runtime-kotlin checkout at $root (TPP_KOTLIN_SOURCES)"; exit 1; }

# name  target  kind  case
jars="peer_deploy.jar //link/tests/interop:peer_deploy.jar peer -
host_deploy.jar //link/examples/starter:host_deploy.jar starter -
host_one_deploy.jar //link/tests/cross:host_one_deploy.jar host two_services_one_package
host_two_deploy.jar //link/tests/cross:host_two_deploy.jar host two_services_two_packages
device_one_deploy.jar //link/tests/cross:device_one_deploy.jar device two_services_one_package
device_two_deploy.jar //link/tests/cross:device_two_deploy.jar device two_services_two_packages"

# The digest of every jar before the build, and again after it: a source that changed during the build means a stamp that may be wrong.
digests() { while read -r name target kind case_name; do echo "$name $(kj_files "$kind" "$root" "$link" "${case_name#-}" | kj_manifest "$root" "$link" | kj_digest)"; done <<< "$jars"; }
before=$(digests)
targets=$(echo "$jars" | awk '{ print $2 }')
# shellcheck disable=SC2086
(cd "$root" && $bazel build $targets --repo_env=ANDROID_HOME="${ANDROID_HOME:-/opt/homebrew/share/android-commandlinetools}")
[ "$(digests)" = "$before" ] || { echo "a Kotlin source changed during the build: run this again"; exit 1; }

mkdir -p "$out"
while read -r name target kind case_name; do
  built=$root/bazel-bin/${target#//}
  built=${built/://}
  cp -f "$built" "$out/$name"
  chmod u+w "$out/$name"
  kj_write_stamp "$out/$name" "$kind" "$root" "$link" "${case_name#-}"
  echo "$out/$name: $(head -n 1 "$out/$name.sources")"
done <<< "$jars"
