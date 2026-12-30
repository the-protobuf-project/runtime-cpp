#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The nanopb library of the adapter references no allocation function (PB_ENABLE_MALLOC is not set): the same test as link/bazel/checks/check_no_alloc.sh, on the
# archives given as arguments (set NM to use a cross nm).
set -u
status=0
for a in "$@"; do
  case "$a" in *.a) ;; *) continue ;; esac
  refs=$("${NM:-nm}" -u "$a" 2> /dev/null | awk 'NF { print $NF }' | grep -E '^_?(malloc|calloc|realloc|free|aligned_alloc|posix_memalign)$|^_?_Zn[wa]' || true)
  if [ -n "$refs" ]; then echo "FAIL: $a references allocation: $refs"; status=1; else echo "PASS: $a references no allocation"; fi
  count=$((${count:-0} + 1))
done
[ "${count:-0}" -gt 0 ] || { echo "FAIL: no archive given"; status=1; }
exit $status
