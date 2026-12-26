#!/usr/bin/env bash
# Fails when a declaration in a public header has no doc comment. A doc comment
# starts with /** , /*! , /// or //! and sits directly before the declaration,
# or follows it on the same line with /**< or ///< . Function bodies, enum
# bodies and include guards are skipped.
# Usage: check_doc_comments.sh [headers...]   (default: every .h and .hpp of every member of tools/members.txt, and of tools)
set -euo pipefail

root="${BUILD_WORKSPACE_DIRECTORY:-$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)}"
if [ "$#" -gt 0 ]; then
  files=("$@")
else
  files=()
  dirs=(tools)
  while IFS= read -r m; do [ -d "$root/$m" ] && dirs+=("$m"); done < <("$root/tools/members.sh")
  while IFS= read -r f; do files+=("$f"); done < <(
    cd "$root" && find "${dirs[@]}" \( -name .git -o -name 'bazel-*' -o -name build \) -prune -o \
      -type f \( -name '*.h' -o -name '*.hpp' \) -print | sort | sed "s|^|$root/|"
  )
fi

check() {
  awk '
    function push(kind) { sp++; kinds[sp] = kind }
    BEGIN { sp = 1; kinds[1] = "decl"; doc = 0; start = 1; incom = 0; guard = ""; gl = -9 }
    {
      line = $0; sub(/^[ \t]+/, "", line); sub(/[ \t]+$/, "", line)
      if (incom) { if (line ~ /\*\//) incom = 0; next }
      if (line == "") next
      if (line ~ /^\/\*[*!]/) { doc = 1; if (line !~ /\*\//) incom = 1; next }
      if (line ~ /^\/\*/) { if (line !~ /\*\//) incom = 1; next }
      if (line ~ /^\/\/[\/!]/) { doc = 1; next }
      if (line ~ /^\/\//) next
      if (line ~ /^#/) {
        if (line ~ /^#include/) doc = 0
        if (line ~ /^#ifndef /) { guard = $2; gl = NR }
        if (line ~ /^#define / && !(NR == gl + 1 && $2 == guard) && start && kinds[sp] == "decl") {
          if (!doc) printf("%s:%d: no doc comment: %s\n", FILENAME, NR, line)
          doc = 0
        }
        next
      }
      trailing = (line ~ /(\/\*\*<|\/\/\/<)/)
      sub(/[ \t]*\/\/.*$/, "", line); sub(/[ \t]*\/\*.*\*\/$/, "", line)
      kind = kinds[sp]
      if (kind == "decl" && start) {
        skip = (line ~ /^(TPP_LINK_STATIC_ASSERT|_Static_assert|static_assert)\(/ || line ~ /^}/ || line ~ /^(public|private|protected):/ || line ~ /^using namespace/ || line ~ /^namespace[^{]*{$/ || line ~ /^extern "C" *{$/ || line ~ /^{/)
        if (!skip && !doc && !trailing) printf("%s:%d: no doc comment: %s\n", FILENAME, NR, line)
        if (!skip) doc = 0
      }
      opens = gsub(/{/, "{", line); closes = gsub(/}/, "}", line)
      if (opens > closes) {
        if (kind == "decl" && start && line ~ /^(namespace|extern "C"|class|struct)/ && line !~ /\(/) push("decl")
        else for (i = 0; i < opens - closes; i++) push("body")
      } else if (closes > opens) { for (i = 0; i < closes - opens && sp > 1; i++) sp-- }
      start = (line ~ /[;{}]$/ || line ~ /^(public|private|protected):/)
    }
    ' "$1"
}

status=0
for f in "${files[@]}"; do
  out=$(check "$f")
  if [ -n "$out" ]; then echo "$out"; status=1; fi
done
[ "$status" -eq 0 ] && echo "PASS: ${#files[@]} headers documented"
exit "$status"
