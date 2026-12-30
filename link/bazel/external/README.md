<!-- SPDX-FileCopyrightText: 2026 The Protobuf Project authors -->
<!-- SPDX-License-Identifier: Apache-2.0 -->
# The programs that tests need from outside this repository

Some tests run another program: the Go or Rust peer of the interop tests, the starter hosts of runtime-go and runtime-rs, an MQTT broker, the Kotlin jars. They are no input of
Bazel, and a test of this repository must never pass without having run one. So each program is a string flag of this package, empty by default. While a flag is empty, the tests
that need it are incompatible (`target_compatible_with`), and Bazel counts them as **skipped** in its summary, the way it counts the tests of `--@tpp_runtime_cc.link//:security=true` when the option
is off. With the flag set, the test gets the value in an environment variable and **fails**, with the command to run, when the program is missing or older than its sources.

| Flag | Tests that need it | The test gets | What it is |
| --- | --- | --- | --- |
| `--@tpp_runtime_cc.link//bazel/external:go_peer=PATH` | the interop tests with a `g` (`*_cg_`, `*_gc_`, `*_gr_`, `*_rg_`, CAN, streaming, protected) | `TPP_INTEROP_GO` | `linkpeer` of runtime-go |
| `--@tpp_runtime_cc.link//bazel/external:rust_peer=PATH` | the interop tests with an `r` | `TPP_INTEROP_RUST` | `linkpeer` of runtime-rs |
| `--@tpp_runtime_cc.link//bazel/external:kotlin_jars=FOLDER` | the interop tests with a `k`, `starter:cross_test`, `starter/cpp:cross_test`, `services_cross` | `TPP_KOTLIN_JARS` | the folder that `link/tests/interop/scripts/build_kotlin_jars.sh` fills, with the stamps |
| `--@tpp_runtime_cc.link//bazel/external:starter_go_host=PATH` | `starter/cpp:cross_go_test`, `:cross_go_c_test` | `TPP_STARTER_GO_HOST` | `starter_host` of runtime-go |
| `--@tpp_runtime_cc.link//bazel/external:starter_rust_host=PATH` | `starter/cpp:cross_rust_test`, `:cross_rust_c_test` | `TPP_STARTER_RUST_HOST` | `starter_host` example of runtime-rs |
| `--@tpp_runtime_cc.link//bazel/external:mqtt_broker=PATH` | `drivers/mqtt:broker_*_test` | `TPP_MQTT_BROKER` | the Go test broker (docs/mqtt.md section 6) |

Local values go in `user.bazelrc` (ignored by git), one line each, for example `common --@tpp_runtime_cc.link//bazel/external:go_peer=/path/to/linkpeer`. CI sets none of them.

The folders of Mbed TLS, OpenSSL and nanopb are repository environment variables in `user.bazelrc` (`common --repo_env=TPP_MBEDTLS_DIR=...`): without one, the tests that need it are
replaced by a test named `skipped_test` that is incompatible, so the summary counts them as skipped too. `tools/check_mbedtls.sh` and `tools/check_nanopb.sh` turn that into a failure.

A test that is run by hand (`bazel-bin/...`, or a script) with its variable unset fails with one line that names the flag; it never says SKIPPED and exits 0.

What a Kotlin jar must be: built from the Kotlin sources there now. `link/tests/interop/scripts/build_kotlin_jars.sh` writes a stamp with a digest of the sources beside each jar, the tests compute the
digest again, and a jar with another digest, no stamp or no file fails with the command to run (`link/tests/interop/README.md`).

`bazelisk test //...` prints, last, "Executed N out of M tests: P tests pass and S were skipped." S is the number of tests that did not run: read it.
`tools/check_both.sh` prints the same counts for the plain and the encrypted run.
