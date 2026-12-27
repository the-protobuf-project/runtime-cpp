# Interop tests

The orchestrator (`interop`) drives two peers through the `linkpeer 1` protocol (`docs/interop.md` of the link repository). The peer is
the C peer (`peer`), the Kotlin peer of runtime-kotlin, the Go peer of runtime-go or the Rust peer of runtime-rs; `run_interop.sh` runs two C peers, `run_cross.sh` runs any pairing (`cross_test`
in `interop.bzl`).

## The Kotlin peer jar

The jar is built by the other repository and is no input of Bazel: build it with
`(cd ../runtime-kotlin && bazelisk build //link/tests/interop:peer_deploy.jar) && touch <jar>` (the test prints the command with the jar's path). `run_cross.sh` finds it at `TPP_KOTLIN_PEER_JAR`, or at
`../runtime-kotlin/bazel-bin/link/tests/interop/peer_deploy.jar`, and the tests that use it are tagged `external`, so Bazel never caches their result.

- Missing jar, or no java: the test fails and prints the build command.
- Jar older than its sources: the test fails with one message that names the newest source file, the jar and the build command. The sources are
  those the jar is built from, and only those: `src/main/**`, `BUILD.bazel` and `*.bzl` of the packages in `kotlin_packages` of `run_cross.sh`
  (`link`, `link/core`, `link/drivers/udp`, `link/tests/interop`) and `MODULE.bazel`, of the checkout next to this repository (or of the
  folder `TPP_KOTLIN_SOURCES`). A newer file anywhere else there (the service tests under `link/tests/services`, examples, `src/test`) is no
  input of the jar and does not fail the test. The list comes from, in runtime-kotlin,
  `bazelisk query 'kind("source file", deps(//link/tests/interop:peer_deploy.jar))' | grep '^//' | sed 's|:.*||' | sort -u`; a new dependency of the
  peer must be added to `kotlin_packages`. The comparison is of modification times: a jar that Bazel found up to date after a
  source was only touched stays older, which is why the printed command ends with `touch` of the jar. Without any sources (a jar from elsewhere, no checkout) one line says that freshness was not checked.
- `--test_env=TPP_INTEROP_KOTLIN=skip`: a missing or stale jar prints SKIPPED and exits 0; such a run counts for nothing.

`run_cross_jar_test.sh` tests these outcomes (fresh, stale, a newer file that is no input, missing, skip, no sources) on temporary folders, with a fake java and a fake orchestrator.

## The Go peer binary

| Peer | Built by | Found at | Skip |
|---|---|---|---|
| Go (`g` in `run_cross.sh`, tests `*_cg_test` and `*_gc_test`, `go_tests.bzl`, and in `stream_tests.bzl`) | `cd ../runtime-go/link && go build -o linkpeer ./cmd/linkpeer` | `TPP_INTEROP_GO` only: `--test_env=TPP_INTEROP_GO=PATH` | Variable unset (the default) or `skip`: one SKIPPED line, exit 0, nothing run, counts for nothing |

With the variable set, a missing binary fails the test and prints the go build command. A binary older than the newest non-test `.go` file of the packages it is built from (`go_packages` of `run_cross.sh`: `cmd/linkpeer`, `internal/peer`, `core`, `wire`)
or than `go.mod` or `go.sum` fails it, naming that file; the Go module folder is `TPP_GO_SOURCES` (set, even empty, means exactly that folder), else the nearest parent folder of the binary with `go.mod` and `cmd/linkpeer`;
with neither, one line says that freshness was not checked. A new dependency of the peer must be added to `go_packages` (the command to list them is in `run_cross.sh`). The Go peer has no `--bad`: its real-time tests run with `--profile none`.
`run_cross_go_test.sh` tests these outcomes on temporary folders. The trace equality tests (`lockstep_equal_*`) run without restarts and not on the harsh link: the order of the completions of one session loss and of the
CANCELs of calls that expired together is unspecified (spec.md sections 7.4 and 8.7), and the C and Go cores differ there.

## The Rust peer binary

| Peer | Built by | Found at | Skip |
|---|---|---|---|
| Rust (`r` in `run_cross.sh`, tests `*_cr_test` and `*_rc_test`, `rust_tests.bzl`, and in `stream_tests.bzl`) | `cd ../runtime-rs && CARGO_INCREMENTAL=0 CARGO_PROFILE_DEV_DEBUG=0 cargo build --offline -p tpp-link --all-features --bin linkpeer`, then copy `target/debug/linkpeer` where you like | `TPP_INTEROP_RUST` only: `--test_env=TPP_INTEROP_RUST=PATH` | Variable unset (the default) or `skip`: one SKIPPED line, exit 0, nothing run, counts for nothing |

It works like the Go peer: a missing binary fails the test and prints the build command; a binary older than the newest non-test `.rs` file of the folders it is built from (`rust_dirs` of `run_cross.sh`: `link/src/bin/linkpeer`, `link/src/core`, `link/src/wire`
and `link/src` itself) or than `Cargo.toml`, `Cargo.lock` or `link/Cargo.toml` fails it, naming that file. The source folder is the Cargo workspace folder, `TPP_RUST_SOURCES` (set, even empty, means exactly that folder),
else the nearest parent folder of the binary with `Cargo.toml` and `link/src/bin/linkpeer` (the binary in `target/debug` of the workspace); a copy elsewhere, with no `TPP_RUST_SOURCES`, is not checked and one line says so.
A new module that the peer uses must be added to `rust_dirs`. The Rust peer has no `--bad` either: the real-time tests run with `--profile none`. `run_cross_rust_test.sh` tests these outcomes on temporary folders.
The tests of the Go peer with the Rust peer (`*_gr_test`, `*_rg_test`: lockstep mild, harsh and long, and the streaming runs) need both variables; with either unset they print SKIPPED.
