<!-- SPDX-FileCopyrightText: 2026 The Protobuf Project authors -->
<!-- SPDX-License-Identifier: Apache-2.0 -->
# Troubleshooting

The texts are the ones these programs printed, unless the row says otherwise. For errors of a call or a session, see [Calls and streams](calls.md#handle-errors-and-reconnects). For the other runtimes, see [link's Troubleshooting](https://github.com/the-protobuf-project/link/blob/main/docs/guides/troubleshooting.md).

| You see | Why | Fix |
| --- | --- | --- |
| `InvalidArgument` from `udp::Connect` | The address is not `"a.b.c.d:port"` (IPv4, no name resolution), or the options or the config are wrong | Write the address as an IPv4 address and a port; check the unit size and the `Config` |
| `Io` and `errno 2` from `serial::Connect` | The device is not there | List `/dev/cu.*` (macOS) or `/dev/tty*` (Linux) and use the real name; `Options::os_error` gives the `errno` |
| `Unsupported` from `serial::Connect` | The limits are not for a byte stream | Use `Limits{... .stream = true}`: Link frames a serial line itself |
| `Io` and `errno 48` from a second `udp::Connect` | Another socket has the port (48 is `EADDRINUSE` on macOS; Linux has another number, not tried) | Stop the other program, or take another `bind_port` |
| `BadState` from a factory | The storage is in use | Close the `Connection` (or `Storage::release()`) before you use it again |
| `Unsupported` from `bluetooth::Connect` on a computer | The binding has a stub there | Use a board with a stack (NimBLE on the ESP32-S3) |
| `NotOpen` from `call` or `publish` | The session is not open | Send after `state() == State::Open` or `Ev::Open`; after a loss, wait for `Ev::Open` again |
| `Ev::NamesDiffer`, `Ev::SchemasDiffer` or `Ev::NoCodec` in `on_event` (the session still opens) | The two ends have another table of names, another schema or no common codec; per the header, with `NamesDiffer` no id is usable | Generate both ends from the same `.proto` and `link.lock`, or give both the same `Config` |
| An `Outcome` with `Unimplemented` | The peer has no handler for the id | Serve the method at the peer; check that both ends use the same ids |
| An `Outcome` with `DeadlineExceeded` | No reply before the deadline | Raise the deadline, or look at the handler |
| An `Outcome` with `Unavailable` | The session ended while the call waited | Wait for `Ev::Open`, then call again; do not repeat a call that is not idempotent without thought |
| An `Outcome` with `InvalidArgument` | The callee refused the value (or found the message too large or malformed) | Send what the contract allows |
| `error: static assertion failed due to requirement 'link_table::Fits(kLimits)'` | Your `Limits` are too small for the table the generator wrote (channels, `max_message`, `handlers`, `stream_window`) | Raise them: the generated header names the numbers (`kChannelsNeeded`, `kHandlersNeeded`, ...) |
| `status()` of a generated service is `BufferTooSmall`, `InvalidArgument` or `BadState` (from the header; not tried) | `Limits::handlers` is too small, a second `Use` or another table, or the `Connection` is closed | See [Generated services](services.md) |
| The program dies with signal 11 when `main` returns, over MQTT | The `tpp_mqtt_ops` is a local variable: the link keeps a pointer to it until the storage says goodbye (seen: the process stopped at an address on the stack) | Make it `static`, or give it the lifetime of the storage |
| `InvalidArgument` from a factory with `Config::security` set | The limits are not `.secure = true`, or the build has no `TPP_LINK_SECURITY` | Set both; a protected link never runs plain |
| A protected link that never opens (`A is not open`) | The crypto library failed, a key differs, or the peer is not protected (`Ev::SecurityRefused`, `Ev::SecurityDiffers`) | Read `Event::refusal()`; check the key of the `key_id` at both ends |
| `Detected incompatible Protobuf Gencode/Runtime versions` from nanopb's generator | The Python package `protobuf` is older than `protoc` | Install a `protobuf` package of the same version as `protoc` (`protoc --version`) |
| `nanopb adapter: SKIPPED, no nanopb folder was given. ...` at CMake | nanopb is never downloaded | Pass `-DTPP_NANOPB_DIR=/path/to/nanopb` |
| `no *.linkvec files in .../link/vectors: link_vectors_test is not built` at CMake | The test vectors are read from a checkout of `link` beside this one | `git clone .../link.git ../link` and `-DTPP_LINK_VECTORS_DIR=../link/vectors` |
| `protoc-gen-link: invalid request: not a CodeGeneratorRequest: the input is empty` | The plugin was started by hand | Run it through `protoc --plugin=...` or `kiln --emit=link=...` |
| `SKIPPED` in the Bazel summary (from the READMEs of this repository; not tried) | A test needs a program or folder that you did not give: the MQTT broker (`--@tpp_runtime_cc.link//bazel/external:mqtt_broker`), nanopb (`TPP_NANOPB_DIR`), Mbed TLS (`TPP_MBEDTLS_DIR`), OpenSSL (`TPP_OPENSSL_DIR`) | Give it in `user.bazelrc`; a name that is not a program fails and prints the build command |
