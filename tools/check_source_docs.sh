#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# Fails when a file-local function of a source file has no comment directly above it.
# check_doc_comments.sh covers the headers: what a header declares is documented there.
# A source file's own helpers (a static function in C, a function in an anonymous
# namespace or a static one in C++) are documented where they are defined: one sentence
# that says what the helper does, and what it returns when that is not plain.
#
# Read: every .c .cc .cpp that git knows of (tracked and new), but golden/ (made by tools).
# Skipped: TEST bodies, members defined out of line (Class::f), macro bodies, a function
# whose `static` is chosen by #if (it is declared, and documented, in a header).
#
# Usage: tools/check_source_docs.sh [ROOT]         ROOT: the repository, or a file of its root
#        tools/check_source_docs.sh --self-test     an undocumented helper must fail, a documented one pass
set -euo pipefail

here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

# Prints FILE:LINE: TEXT for each undocumented file-local function of the files given.
check() {
  awk '
    function reset() { stmt = 0; prev_doc = 0 }
    function local_now(  i) { for (i = 1; i <= n; i++) if (an[i]) return 1; return 0 }
    FNR == 1 { depth = 0; n = 0; incom = 0; inpp = 0; reset() }
    {
      line = $0; sub(/^[ \t]+/, "", line); sub(/[ \t\r]+$/, "", line)
      if (inpp) { if (line !~ /\\$/) inpp = 0; next }
      if (incom) { if (line ~ /\*\//) { incom = 0; prev_doc = 1 }; next }
      if (line ~ /^\/\*/) { if (line !~ /\*\//) incom = 1; else prev_doc = 1; next }
      if (line ~ /^\/\//) { prev_doc = 1; next }
      if (line == "") next
      code = line
      gsub(/"([^"\\]|\\.)*"/, "\"\"", code); gsub(/\x27([^\x27\\]|\\.)*\x27/, "\x27\x27", code)
      sub(/[ \t]*\/\/.*$/, "", code); gsub(/\/\*[^*]*\*+([^\/*][^*]*\*+)*\//, "", code); sub(/[ \t]+$/, "", code)
      if (code ~ /^#/) { if (code ~ /\\$/) inpp = 1; next }
      top = (depth == n)
      if (top && !stmt) {
        if (code ~ /^[A-Z_][A-Z0-9_]*\(.*\)$/) { reset(); next }   # a macro that makes tests: no body here
        stmt = 1; s_line = FNR; s_doc = prev_doc; s_first = code; s_text = ""
      }
      opens = gsub(/{/, "{", code); closes = gsub(/}/, "}", code)
      if (stmt && top) {
        s_text = s_text " " code
        if (opens > closes || code ~ /;$/ || code ~ /}$/) {
          if (s_first ~ /^namespace[ \t]*[A-Za-z_:]*[ \t]*\{/) {
            n++; an[n] = (s_first ~ /^namespace[ \t]*\{/); depth++; reset(); next
          }
          if (s_first ~ /^extern "" *\{/) { n++; an[n] = 0; depth++; reset(); next }
          head = s_text; sub(/\{.*$/, "", head); sub(/^ +/, "", head); sub(/ +$/, "", head)
          before = s_text; sub(/\(.*$/, "", before)
          fn = opens > 0 && head ~ /\)[ \t]*((const|noexcept|override|final)[ \t]*)*(->[ \t]*[A-Za-z0-9_:<>*&, ]+)?$/
          fn = fn && s_first !~ /^(if|for|while|switch|return|else|do|case|namespace|extern|struct|class|enum|union|typedef|using|TEST|TEST_F|TEST_P)([^A-Za-z0-9_]|$)/
          fn = fn && before !~ /=/ && head !~ /\)[ \t]*;/
          name = before; sub(/^.*[ \t*&]/, "", name)
          local = (s_first ~ /^static[ \t]/ || local_now()) && s_first != "static"
          if (fn && local && name !~ /::/ && !s_doc) printf("%s:%d: no comment above: %s\n", FILENAME, s_line, substr(s_first, 1, 110))
          reset()
        }
      }
      depth += opens - closes
      while (depth < n) n--
      if (depth == n && !stmt) prev_doc = 0
    }
  ' "$@"
}

if [ "${1:-}" = --self-test ]; then
  work=$(mktemp -d)
  trap 'rm -rf "$work"' EXIT
  (cd "$work" && git init -q && mkdir -p a)
  printf '/* Doubles x. */\nstatic int twice(int x) { return 2 * x; }\nstatic int g; /* a global */\n#define M(x) \\\n  static int x(void) { return 0; }\nint pub(void) { return twice(g); }\n' > "$work/a/ok.c"
  printf 'namespace {\n/// Halves x.\nint Half(int x) { return x / 2; }\nstruct S { int f() { return 1; } };\n}  // namespace\nint S2::g() { return 0; }\n' > "$work/a/ok.cc"
  bash "$0" "$work" > /dev/null || { echo "FAIL: self-test: documented helpers failed"; bash "$0" "$work"; exit 1; }
  printf 'static int bare(int x) {\n  return x;\n}\n' > "$work/a/bad.c"
  printf 'namespace {\nint Bare() { return 0; }\n}  // namespace\n' > "$work/a/bad.cpp"
  out=$(bash "$0" "$work" || true)
  case "$out" in *"a/bad.c:1:"*"a/bad.cpp:2:"*) ;; *) echo "FAIL: self-test: undocumented helpers passed: $out"; exit 1 ;; esac
  echo "PASS: self-test: a documented static, anonymous-namespace helper, global and macro pass; an undocumented C and C++ helper fail"
  exit 0
fi

root="${1:-${BUILD_WORKSPACE_DIRECTORY:-$(cd "$here/.." && pwd)}}"
if [ -f "$root" ]; then
  root="$(cd "$(dirname "$(python3 -c 'import os,sys; print(os.path.realpath(sys.argv[1]))' "$root")")" && pwd)"
fi
cd "$root"

files=()
while IFS= read -r f; do [ -f "$f" ] && files+=("$f"); done < <(
  git ls-files --cached --others --exclude-standard -- '*.c' '*.cc' '*.cpp' | grep -v '/golden/' | sort -u
)
out=$(check ${files[@]+"${files[@]}"})
if [ -n "$out" ]; then
  echo "$out"
  echo "FAIL: $(printf '%s\n' "$out" | wc -l | tr -d ' ') file-local functions have no comment above them (one sentence: what it does)"
  exit 1
fi
echo "PASS: the file-local functions of ${#files[@]} source files have a comment"
