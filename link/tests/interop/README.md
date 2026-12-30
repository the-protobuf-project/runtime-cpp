<!-- SPDX-FileCopyrightText: 2026 The Protobuf Project authors -->
<!-- SPDX-License-Identifier: Apache-2.0 -->
# Interop tests

The orchestrator (`interop`) drives two peers through the `linkpeer 1` protocol (`docs/interop.md` of the link repository). The peer is
the C peer (`peer`), the Kotlin peer of runtime-kotlin, the Go peer of runtime-go or the Rust peer of runtime-rs; `run_interop.sh` runs two C peers, `run_cross.sh` runs any pairing (`cross_test`
in `interop.bzl`).

## The Kotlin peer jar

The jars are built by the other repository and are no input of Bazel. One command builds them all (the peer, the starter host and the four jars of the mixed tests) in
`../runtime-kotlin`, copies them into `.kotlin-jars` of this repository (git-ignored; `TPP_KOTLIN_JARS` names another folder) and writes beside each jar a stamp, `JAR.sources`:
a digest of the Kotlin sources it was built from, with one SHA-256 line for each source file.

```sh
link/tests/interop/scripts/build_kotlin_jars.sh
```

`run_cross.sh` finds the jar at `TPP_KOTLIN_PEER_JAR`, or at `.kotlin-jars/peer_deploy.jar`, and the tests that use it are tagged `external`, so Bazel never caches their result.
The check is of content, never of time stamps (`kotlin_jar.sh`, which the three cross scripts source): the test lists the source files again, computes the digest and compares it
with the stamp. A build with a warm Bazel cache that leaves an old jar is fresh when its sources are the ones there now, and a copy that keeps time stamps is stale when one byte changed.

- Missing jar, or no java: the test fails and prints the command above.
- No stamp, or a stamp with another digest: the test fails with one message that names the first file that differs (changed, added or removed), the jar and the command. The sources are
  those the jar is built from, and only those: `src/main/**`, `BUILD.bazel` and `*.bzl` of the packages in `kj_files` of `kotlin_jar.sh`
  (`link`, `link/core`, `link/drivers/udp`, `link/tests/interop`) and `MODULE.bazel`, of the checkout next to this repository (or of the
  folder `TPP_KOTLIN_SOURCES`). A file anywhere else there (the service tests under `link/tests/services`, examples, `src/test`) is no
  input of the jar and does not count. The list comes from, in runtime-kotlin,
  `bazelisk query 'kind("source file", deps(//tests/interop:peer_deploy.jar))' | grep '^//' | sed 's|:.*||' | sort -u`; a new dependency of the
  peer must be added to `kj_files`. The sources are read as they are in the working tree, committed or not: an uncommitted change that was built into the jar is fresh. Without any sources (a jar from elsewhere, no checkout) one line says that freshness was not checked.
- Nothing skips it: a missing, stamp-less or stale jar FAILS the test with the command to run. A run without any jar is skipped by Bazel before the test starts, because the flag `--@tpp_runtime_cc.link//bazel/external:kotlin_jars=FOLDER` (the folder that `build_kotlin_jars.sh` writes; `TPP_KOTLIN_JARS` in the test) is empty by default: the test shows as SKIPPED in the summary. The old switches `TPP_INTEROP_KOTLIN=skip` and `TPP_CROSS_KOTLIN=skip` are gone.

`run_cross_jar_test.sh` tests these outcomes (fresh, newer time stamps with the same content, one byte changed under an old time stamp in each folder, a file that is no input, an added and a removed source, no stamp, missing, the old switch that no longer skips, no sources) on temporary folders, with a fake java and a fake orchestrator.

## The Go peer binary

| Peer | Built by | Found at | Skip |
|---|---|---|---|
| Go (`g` in `run_cross.sh`, tests `*_cg_test` and `*_gc_test`, `go_tests.bzl`, and in `stream_tests.bzl`) | `cd ../runtime-go/link && go build -o linkpeer ./cmd/linkpeer` | The flag `--@tpp_runtime_cc.link//bazel/external:go_peer=PATH` (the test gets it as `TPP_INTEROP_GO`) | Flag empty (the default): Bazel skips the test and the summary says SKIPPED; the script run by hand with the variable unset fails with one line that names the flag |

With the flag set, a missing binary fails the test and prints the go build command. A binary older than the newest non-test `.go` file of the packages it is built from (`go_packages` of `run_cross.sh`: `cmd/linkpeer`, `internal/peer`, `core`, `wire`, and `can` and `can/isotp` for the CAN mode)
or than `go.mod` or `go.sum` fails it, naming that file; the Go module folder is `TPP_GO_SOURCES` (set, even empty, means exactly that folder), else the nearest parent folder of the binary with `go.mod` and `cmd/linkpeer`;
with neither, one line says that freshness was not checked. A new dependency of the peer must be added to `go_packages` (the command to list them is in `run_cross.sh`). The Go peer has no `--bad`: its real-time tests run with `--profile none`.
`run_cross_go_test.sh` tests these outcomes on temporary folders. The trace equality tests (`lockstep_equal_*`) run without restarts and not on the harsh link: the order of the completions of one session loss and of the
CANCELs of calls that expired together is unspecified (spec.md sections 7.4 and 8.7), and the C and Go cores differ there.

## The Rust peer binary

| Peer | Built by | Found at | Skip |
|---|---|---|---|
| Rust (`r` in `run_cross.sh`, tests `*_cr_test` and `*_rc_test`, `rust_tests.bzl`, and in `stream_tests.bzl`) | `cd ../runtime-rs && CARGO_INCREMENTAL=0 CARGO_PROFILE_DEV_DEBUG=0 cargo build --offline -p tpp-link --all-features --bin linkpeer`, then copy `target/debug/linkpeer` where you like | The flag `--@tpp_runtime_cc.link//bazel/external:rust_peer=PATH` (the test gets it as `TPP_INTEROP_RUST`) | Flag empty (the default): Bazel skips the test and the summary says SKIPPED; the script run by hand with the variable unset fails with one line that names the flag |

It works like the Go peer: a missing binary fails the test and prints the build command; a binary older than the newest non-test `.rs` file of the folders it is built from (`rust_dirs` of `run_cross.sh`: `link/src/bin/linkpeer`, `link/src/core`, `link/src/wire`
and `link/src` itself) or than `Cargo.toml`, `Cargo.lock` or `link/Cargo.toml` fails it, naming that file. The source folder is the Cargo workspace folder, `TPP_RUST_SOURCES` (set, even empty, means exactly that folder),
else the nearest parent folder of the binary with `Cargo.toml` and `link/src/bin/linkpeer` (the binary in `target/debug` of the workspace); a copy elsewhere, with no `TPP_RUST_SOURCES`, is not checked and one line says so.
A new module that the peer uses must be added to `rust_dirs`. The Rust peer has no `--bad` either: the real-time tests run with `--profile none`. `run_cross_rust_test.sh` tests these outcomes on temporary folders.
The tests of the Go peer with the Rust peer (`*_gr_test`, `*_rg_test`: lockstep mild, harsh and long, and the streaming runs) need both flags; with either empty Bazel skips them.

## Protected peers

A peer is a required side (spec.md section 10.2) when it is started with a pre-shared key; the rest of the protocol (`linkpeer 1`) does not change. The options are on the command line of the peer, not lines of the protocol:

| Option | Meaning |
|---|---|
| `--key HEX64` | The 32-byte pre-shared key, 64 hex digits. The peer then calls the core's `tpp_link_security_enable` (or its equivalent) after every `init` and every `restart`: a link that was asked to be protected and could not be is not built, and `init` answers `rc` with the error. |
| `--key-id N` | The key_id of the key (0..255, default 0) and of the peer's own handshakes. The peer has no other key: it answers UNKNOWN_ID to any other key_id. |
| `--wrong-key` | Flips the first bit of the key, to test a handshake that must be refused. Needs `--key`. |

Further lines of a protected peer, in the grammar of the event lines: `event SECURITY_REFUSED STATUS` (event 13: STATUS is the final ACK status, 2 TOO_LARGE, 3 UNKNOWN_ID, 4 UNSUPPORTED, 7 MALFORMED or 8 AUTH), `event SECURITY_DIFFERS 0` (event 14) and `event LOST 7` (the cause SECURITY). A peer that is not protected never prints the first two. The orchestrator ignores a LOST with a cause above 5 in its counts.

The C peer takes the key from the host test provider (Mbed TLS, `link/tests/security/provider`): it is built with it only when `TPP_MBEDTLS_DIR` is set and the core is built with `--@tpp_runtime_cc.link//:security=true`; otherwise `--key` is refused with exit code 2. Units must be at least 45 bytes with the CRC trailer (`--mtu 64` in the tests): the unit floor of a protected link is 41 (spec.md section 4.2), and the soak's sizes 24 and 40 are below it.

The tests (`sec_tests.bzl`, `run_sec.sh`; the key of the tests is a fixed value that protects nothing, key_id 7):

- `lockstep_mild_sec_test`, `lockstep_harsh_sec_test`, `lockstep_reorder_sec_test`: two protected C peers, the same checks as the plain runs, with restarts.
- `stream_scenarios_sec_test`, `stream_mild_sec_test`: the scripted streaming scenarios and a long streaming run, protected.
- `wrong_key_sec_test` (scenario `sec-wrong-key`): keys that differ; neither opens, both print `event SECURITY_REFUSED 8`. `one_side_off_sec_test` and `other_side_off_sec_test` (scenario `sec-one-side-off`): one side has no key; neither opens, the protected side prints `event SECURITY_DIFFERS 0` (and `SECURITY_REFUSED 4` when it started the handshake), the other prints no security line. The two scenarios run by name only: `--scenario all` leaves them out.
- `lockstep_wrong_key_sec_test`, `lockstep_one_side_off_sec_test`: a lockstep run with a wrong key or one side off must fail the way a failed check does (nothing opens, the run hangs to its bound).
- Without `TPP_MBEDTLS_DIR` one test (`sec_skipped_test`) stands in for them and is incompatible, so the summary counts it as skipped; without the option the tests are incompatible and Bazel skips them.

A Go, Rust or Kotlin peer follows by taking the three options, printing the event lines above, and passing the same runs. The real-time profile (`--udp`, `--can-udp`) of the C peer takes `--key` and `--key-id` (before `--udp` or `--can-udp`; not `--wrong-key`); the Go peer's real-time profile does not, so the protected runs over CAN frames are two C peers.

### Protected peers of different languages

`sec_cross_tests.bzl` runs seven tests for each of the twelve pairings of the C (`c`), Go (`g`), Rust (`r`) and Kotlin (`k`) peers, both roles of each (`cg`, `gc`, `cr`, `rc`, `gr`, `rg`, `ck`, `kc`, `gk`, `kg`, `rk`, `kr`), with the key and key_id of the C tests, through `run_cross.sh`
(the options of a side come from `TPP_PEER_ARGS_A` and `TPP_PEER_ARGS_B`, set by the `env` of the test): `lockstep_mild_sec_PAIR_test` and `lockstep_harsh_sec_PAIR_test` (3 seeds, 2000 messages, one restart, `--mtu 64`), `stream_scenarios_sec_PAIR_test` and
`stream_mild_sec_PAIR_test`, `wrong_key_sec_PAIR_test` (A with the key, B with `--wrong-key`), `one_side_off_sec_PAIR_test` (B without a key) and `other_side_off_sec_PAIR_test` (A without a key). The tests are left out like those of the C peers (needs the core built with
`--@tpp_runtime_cc.link//:security=true` and the Mbed TLS folder), and the peers are found as for the plain runs: a test with a `g` or an `r` and its flag (`go_peer`, `rust_peer`) empty is skipped by Bazel
(a missing or stale Kotlin jar fails, with the flag `kotlin_jars` set); a missing or stale binary fails and prints its build command. The Kotlin peer takes the options since runtime-kotlin commit 59a2bb5: the pairings with it run only with a jar built after that.
Not run: protected runs over UDP, trace equality of protected peers (the keys of each handshake are drawn at random), the runs of `lockstep_*_wrong_key` and `lockstep_*_one_side_off` (they must fail) with a peer of another language, and the Kotlin peer with itself.

## CAN frames

The CAN binding (spec.md 4.8, `link/drivers/can`) runs between peers over the test-only UDP frame port (`link/platforms/stacks/can/udp`): one CAN frame in each datagram on 127.0.0.1. Nothing here touches a bus or a controller.

| Where | What |
|---|---|
| Peer | `peer [--key HEX64 [--key-id N]] --can-udp LOCAL PEER [--fd]`, as `linkpeer --can-udp` of the Go peer. The init line takes FLAGS 5 (anything else: `err init failed: FLAGS must be 5 over CAN frames`); UNIT is the unit size U (24 to 65535) and max_packet is U - 4. Role A sends on 0x100 and receives on 0x101, role B the other way round. Classic frames carry 8 bytes; `--fd` is CAN FD with 64 bytes and the bit rate switch. BS 0, STmin 0, hand-over H 1. There is no `--bad`: the link is the plain loopback. The C peer makes its link with `tpp_link_can_connect` and steps the conn. |
| Counters | The C peer prints its counters of the binding on **stderr** at quit: `can-counters bad_frame N unexpected N seq N rx_full N n_as N n_ar N n_bs N n_cr N rx_overrun N fc_abort N`. They are not lines of the protocol (the orchestrator fails on a line outside the grammar). The Go peer prints none. |
| Orchestrator | `interop --can [--fd] [--seeds N] [--messages M] [--mtu N]`: the soak traffic in real time, FLAGS 5, unit 244 unless `--mtu`, `--profile none`. `interop --can-script [--fd]`: a scripted run, a session, an acknowledged publish each way, a best-effort publish (checked as sent), a call, a ping, a message of 4,500 bytes each way and a call of 4,500 bytes each way with a reply of 4,500 bytes (`run_can.cc`). |
| Tests | `can_tests.bzl`: `can_script_{classic,fd}_{cc,cg,gc}_test`, `can_soak_{classic,fd}_{cc,cg,gc}_test` and, with `--@tpp_runtime_cc.link//:security=true` and the Mbed TLS folder, `can_script_sec_cc_test` and `can_soak_sec_cc_test`; `peer_can_grammar_test`. The Go peer is found as for the other runs (`--@tpp_runtime_cc.link//bazel/external:go_peer`: empty is skipped by Bazel; missing or stale fails and names the build command). |

What a test may assert: a UDP datagram can be lost under load (Link repairs the unit, as it does a lost frame), so a run may show `n_bs`, `n_cr`, `fc_abort` or `rx_full` counts and Link retransmits, and the tests do not ask for none. `run_cross.sh` asks that every C peer's `bad_frame`, `n_as` and `n_ar` are 0
(a bad frame is a frame that was on the bus and was wrong, and an N_As or N_Ar is a port that did not take or confirm a frame: none of these is the loss of a datagram), and the orchestrator asks for the ledger of the soak (every message once, in order) and for each step of the script within 20 s.
A stream of items (`--streams`) is lockstep only, in the C and the Go peer: the stream of the CAN runs is the soak traffic. The Go peer's real-time profile has no `--key`, so the protected pair is C with C.
