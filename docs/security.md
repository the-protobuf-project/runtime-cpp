<!-- SPDX-FileCopyrightText: 2026 The Protobuf Project authors -->
<!-- SPDX-License-Identifier: Apache-2.0 -->
# Link security in the C core: design note

Status: design of runtime-cpp#15 (spec side: link#18), written 2026-12-28. The code follows this note step by step; where the code differs, the note is changed in the same commit.

**An independent review is needed before a product relies on any of this** (spec.md section 10, first paragraph). Nothing here has had one, and nothing in this repository is called secure. What is Link's own and needs the review first: the prologue, the SEALED packet, the replay window, the plain packets of the handshake, and the glue of the state machine below.

## 1. Rules of this work

- Link writes no cryptography. X25519, ChaCha20-Poly1305, SHA-256, HMAC-SHA-256 and the random generator are called through `tpp_link_crypto` (`tpp/link/security.h`), a struct of function pointers with `struct_size`, in the style of `tpp_link_conn_hooks`. The core holds the Noise state machine and Link's framing of spec.md section 10, nothing else.
- Off by default. The option is `--@tpp_runtime_cc.link//:security=true` (`TPP_LINK_SECURITY`, CMake `TPP_LINK_SECURITY`), declared like `streaming`. Without it every new file is empty (one `#if` around the whole file), every hook in an old file is inside `#if TPP_LINK_SECURITY`, and `tools/size_report.sh` gives the numbers it gave before (cortex_m4 21,495 bytes of text).
- Never plain by accident. A required side never sends or accepts a plain SETUP, message, PING or CLOSE (spec.md 3.7). A build without the option has no way to become required: `tpp_link_security_enable` is not defined there, so a program that calls it does not link. A required side whose crypto interface fails does not fall back to plain: it refuses (section 7) or loses the session.
- Keys: the application supplies them (`key_for`); Link stores none and logs none. The 32-byte pre-shared key is read when it is mixed in and wiped at once. No key storage design beyond spec.md 10.4.

## 2. The build option and the files

| Part | Where |
|---|---|
| Public header: crypto interface, security config, events, two calls | `link/include/tpp/link/security.h` |
| Noise handshake object (symmetric state, 4 messages, Split) | `link/src/tpp/link/security/noise*.c`, `link/include/tpp/link/security/noise.h` (public: `state.h` includes it) |
| Link's framing: prologue, SECURE messages, SEALED packet, replay window | `link/src/tpp/link/security/` (`prologue.c`, `handshake.c`, `seal.c`, `replay.c`) |
| State | `struct tpp_link` gets one member `sec` under `#if` (state.h); its type is in `link/include/tpp/link/security/sec_state.h` |
| Hooks in the old files, each inside `#if TPP_LINK_SECURITY` | receive.c, scheduler.c, hello*.c, setup*.c, rx_*.c, chan_*.c, report.c, events.h |
| Test provider (host only) | `link/tests/security/provider/` over Mbed TLS, found through `TPP_MBEDTLS_DIR` |

Layering: the security library depends on data, events, packet and state; session and io depend on it. The data layer never calls the security library; it reads fields of `l->sec` through inline helpers (for example the packet size). A step that needs the session (queue the SETUP) is done by the caller in the session or io library after the security call returns.

## 3. The crypto interface

Members (all required; `tpp_link_security_enable` refuses a NULL one): `keypair`, `dh`, `hash`, `hmac`, `seal`, `open`, `equal`, `wipe`. Results: `TPP_LINK_CRYPTO_OK`, `_E_FAIL`, `_E_AUTH` (open: the tag failed), `_E_REJECTED` (dh: the library refused the point).

- `keypair` draws from the platform's cryptographic generator and returns the private and the public X25519 value. It is the only place randomness enters, so a build or platform without a generator has no `keypair` and cannot enable security (spec.md 10.2). A test harness returns fixed pairs through it (the `ephemeral` steps of the vectors).
- `hash` and `hmac` take two input parts (`a`, `b`) so that `h || data` and `T(n) || n` need no copy buffer, and their `out` may be the buffer of an input (the inputs are read in full before `out` is written): MixHash writes `h` over itself and the HKDF keeps its temporary key in its last output. `hmac` takes any key length (RFC 4231 has long keys); Noise always passes 32.
- `seal` and `open` are ChaCha20-Poly1305 with a 12-byte nonce given by the core (4 zero bytes, then the counter, 64 bits little-endian) and any associated data (the handshake hash, or empty for packets). `in` and `out` may be one buffer: SEALED packets are encrypted in place.
- `equal` is constant time. `wipe` cannot be optimised away. The core zero-checks the X25519 result itself, with `equal`, because libraries differ (spec.md 10.3).

## 4. What the application supplies

`tpp_link_security`: the crypto interface (it must outlive the link), `key_for(user, key_id, key[32])`, the `key_id` of its own handshakes (0..255), and a scratch buffer.

The scratch buffer is not in the spec. A SEALED packet is decrypted into a buffer that is not the caller's `const` input, and the inner packet is parsed from there. The size is `max_packet - 21` bytes of the link's own max_packet. Spec.md 10.9 estimates about 230 bytes more per link and counts no such buffer. A buffer that the application gives at enable time keeps the state block, its layout and the config struct as they are. Spec.md 10.9 now says so (link#18).

`tpp_link_security_enable` is called after `tpp_link_init` and before the first transport up, in CLOSED. It checks the structs, the members of the crypto interface and that the scratch buffer holds max_packet - 21 bytes (INVALID_ARGUMENT otherwise). It copies four fields (crypto pointer, key_for, user, key_id) and the scratch pointer into `l->sec`. It changes nothing when it fails.

## 5. Where the handshake sits

HELLO is untouched except bit 1 (SECURE) of the capabilities byte, set at a required side. When the state becomes ESTABLISHED (hello_rx.c `establish`), a required side calls `tpp_link_sec_established` instead of `tpp_link_setup_queue`:

1. peer's SECURE bit 0: raise SECURITY_DIFFERS once (a hint, nothing else changes);
2. role: the larger my_nonce is the initiator;
3. unit floor (usable size below 41): do not start; secure_refused, SECURITY_REFUSED(TOO_LARGE); the answer to the peer's SECURE message is TOO_LARGE;
4. initiator only: `key_for(key_id)`; none: do not start, UNKNOWN_ID;
5. initiator only: build message 1 (prologue, Noise start, psk, write1) and queue it on channel 0 as opcode 3 with ACKREQ, seq 0. The responder queues nothing.

The 36-byte prologue needs the peer's HELLO bytes 1 and 10..17 as received (the session keeps a masked copy of the capabilities, so `sec` keeps the two raw bytes) and ours as sent (rebuilt from the configuration, with the same function as hello_tx.c uses for the fixed bytes).

SECURE messages travel the ordinary channel 0 paths: admission (opcode 3, ACKREQ MUST, 64-byte limit), final ACK, retransmission and BUSY resend of the same slot bytes, and the 9-send rule. Delivery of opcode 3 goes to `tpp_link_sec_deliver` (from setup_ctl.c), which runs the checks of spec.md 10.3 step 2 and 3 in order and returns the final status.

- Responder, on message 1: Noise read, then it builds message 2 (keypair, ee, zero check) before it answers, so a bad point is AUTH and no message 2 exists; Split gives keyed; message 2 is queued (seq 0 of its channel 0).
- Initiator, on message 2 (only after it has taken message 1): suite and key_id equal to those sent; Noise read; Split; keyed.
- The SETUP (seq 1) is queued by the session when the side is keyed and its own SECURE message has final ACK OK (the report of an ended channel 0 message, and at Split when that ACK came first). A side with secure_refused queues no SETUP.
- A refusal (the five statuses, given or received, the floor, the own key) sets secure_refused, wipes every key, raises SECURITY_REFUSED once and leaves setup_timeout running (spec.md 8.6). An unexpected SECURE message is answered UNSUPPORTED and is no refusal.

## 6. SEALED packets

Send (scheduler.c, at the moment a packet is taken, spec.md 3.7): the packet is built as today, classified, and if it is not a handshake packet it is moved up 5 bytes, encrypted in place with the send key and the counter, and given the control byte `30`. Plain: HELLO, SECURE messages (all fragments), and the ACKs of a SECURE message. The ACK rule needs a note per channel 0 receiver (the last finished message was a plain SECURE message), kept as a flag of `sec`. The counter is used up at FFFFFFFF: the session is lost with cause SECURITY inside the call. A failing `seal` loses the session the same way; nothing is sent plain.

The packet size of a message is the usable size minus 21 when keyed, except for a SECURE message (it travels plain). Spec.md 3.7 says "for every message that travels sealed"; the vectors at unit 41 decide the rest.

Receive (receive.c): type 3 at an off side stays BAD_TYPE before the CRC. At a required side it passes steps 2 to 4, step 5 checks the reserved bits, and in ESTABLISHED and OPEN the nine checks of spec.md 3.7 run in order (not keyed: NO_KEYS; shorter than 24: TRUNCATED; replay; tag; mark seen; inner type; inner packet from step 5 on). Replay window: highest counter and a 64-bit map, marked only after the tag verified. Plain DATA and ACK packets at a required side meet the PLAIN rule (3.7 table) before sections 5.1 and 6.3.

CLOSE: sealed when keyed. Local close keeps the send key until the CLOSE is taken, then wipes it; a required side that is not keyed sends no CLOSE. The session-lost procedure wipes the handshake state, both keys, the counters and the replay window.

## 7. State and RAM per link

`tpp_link_sec`, 32-bit target: crypto, key_for and user pointers (12), scratch pointer (4), key_id, flags, role and status bytes, the two raw HELLO bytes (8), send counter and replay hi (8), replay map (8), then one union: the Noise state (h, ck, k, e, re, 160 bytes) or the two cipher keys, which take the place of e and re (Split writes them there; hs_msg.c asserts it). Measured (GCC 13.2, Cortex-M4, 2026-12-28): `tpp_link_sec` is 208 bytes and the state of a link with counters is 224 bytes larger with the option (296 to 520 for the test shape in the size probe); spec.md 10.9 says about 230 plus 16 for the counters. The scratch buffer (max_packet - 21) is the application's.

Code and stack, GCC 13.2 at -Os, streaming and counters on (`tools/size_report.sh link cortex_m4 rv32imac`, with `BAZEL_FLAGS=--@tpp_runtime_cc.link//:security=true` for the option on; `tools/stack_report.sh --cross CONFIG link`, with `CFLAGS=-DTPP_LINK_SECURITY=1` for the option on). The "after" column and both rv32imac rows were measured again on 2026-12-28 and are the numbers of the README; "before" is the state before the size and stack work of runtime-cpp#15 step 2:

| | before | after |
|---|---:|---:|
| text, option off (unchanged since before the option) | 21,495 | 21,495 |
| text, option on | 26,398 | 25,705 |
| stack of `receive`, option off | 532 | 532 |
| stack of `receive`, option on | 904 | 576 |
| text, option on, rv32imac | not measured | 33,829 (off 28,549) |
| stack of `receive`, option on, rv32imac | not measured | 624 (off 608) |

The spec.md 10.9 estimate of 2 to 3 KB of code was low: the option adds 4,210 bytes of text (3,604 of them in the files of the library and 606 in the hooks of the core, direct GCC build; the library's own X25519, ChaCha20-Poly1305, SHA-256 and HMAC come on top, and its stack during X25519 is outside the figure, spec.md section 13). Per function (direct GCC build of every source with the same flags, bytes of text and of stack frame; a dash is a function that no longer exists):

| function | text before | text after | stack before | stack after |
|---|---:|---:|---:|---:|
| `sec_deliver` (checks, both answers, the keys inlined) | 468 | 396 | 240 | 112 |
| `hkdf`, `noise_mix_key`, `noise_psk`, `noise_split` | 176 + 98 + 128 + 106 | 152 + 0 (inline) + 68 + 60 | 80, 112, 144, 40 | 72, 0, 40, 32 |
| `write1`, `write2`, `read1`, `read2`, `put_e`, `get_e` | 102 + 108 + 96 + 100 + 56 + 52 | 152 + 136 + 42 (`write`, `read`, `mix_pub`; the four old names are inline) | 48, 48, 32, 32, 16, 16 | 48, 48, 32 |
| `mix_dh` | 128 | 124 | 56 | 40 |
| `tpp_link_sec_start` | 150 | 92 (+ `with_key` 70, `begin` 32) | 128 | 80 |
| `tpp_link_sec_keys` | 124 | 40 | 32 | 16 |
| `tpp_link_sec_established` | 170 | 122 | 56 | 16 |
| `tpp_link_sec_queue` | 78 | 54 | 104 | 48 |
| `tpp_link_rx_sealed` (the inner packet is parsed and dispatched in `rx_unit`) | 168 | 100 | 64 | 24 |

What was done, without own cryptography and without weakening a check: (1) the Noise object computes in place: the HKDF writes its outputs where they stay (ck, k, and for MixKeyAndHash e), keeps its temporary key in its last output, and the DH result goes into k, whose old value is dead; so no function holds a key or a temporary on its stack, and the copies and wipes of o1, o2, o3 and k1, k2 are gone. This needs the interface to allow the output of hash and hmac to be the buffer of an input (security.h says so; primitives_test checks the host provider). (2) Split writes the two cipher keys over e and re, so the keys are never copied. (3) The pre-shared key is read into e, never into a local. (4) A SEALED packet is opened by `rx_sealed` and its inner packet is parsed and processed by the same code as a plain one in `rx_unit`: one packet structure on the stack, not two, and the dispatch is shared. (5) One write and one read function for the four messages, the SECURE message is built once with its two-byte head and queued from that buffer. (6) A failed handshake leaves its state to `tpp_link_sec_refuse`, which wipes it, instead of wiping in each place. What did not change: every check of the handshake and of the SEALED packet, the order of the checks, and every status.

Budgets for a build with the option on are a proposal and are not set in `checks.conf`: .scratch/lead/spec10/ (file 7). `checks.conf` has two guards for the build with the option off (21,495 bytes of text and 532 bytes of stack on Cortex-M4 must not move).

## 8. Error codes

Noise object: `TPP_LINK_NOISE_OK`, `_E_ARG`, `_E_CRYPTO`, `_E_AUTH`. E_AUTH is a failed tag, a rejected point or an all-zero X25519 result; the SECURE message is answered AUTH (status 8, counted in AUTH). E_CRYPTO (the interface failed, for example the random source) is, by spec.md 10.3 "Failure of the crypto interface", neither AUTH nor a bad peer: the side that reads the message answers it UNSUPPORTED and refuses (SECURITY_REFUSED with UNSUPPORTED), an initiator that cannot build message 1 does not start (the unit floor and the own key come first, and the key pair is then not asked for), a failed `seal` of a packet loses the session (cause SECURITY), and a failed `open` that is not a failed tag is dropped as AUTH and not marked. Nothing is sent plain. `neg_failure_test` and `neg_fault_test` run this, including a sweep that fails each operation of the interface once at either side.

## 9. Test plan and what ran (2026-12-28)

1. Primitives through the interface against RFC 7748 (X25519), RFC 8439 (ChaCha20-Poly1305), SHA-256 (FIPS 180 vectors in the library), RFC 4231 (HMAC-SHA-256) and RFC 5869 (HKDF, built from the interface HMAC and compared); the output of hash and hmac over an input. Provider: Mbed TLS 3.6 from `TPP_MBEDTLS_DIR`, not vendored; without the variable the tests are skipped with one message.
2. The Noise object against every entry of `vectors/noise` (messages 1 and 2 byte for byte, the handshake hash, the four transport messages) before any Link code uses it.
3. The vector runner runs `security.linkvec` and `security_streaming.linkvec` (189 cases need `security=required`): link keys `security`, `key_id`, `keys`; steps `ephemeral` and `send_counter` (a test-only hook, `link/tests/security/counter_hook.h`, not in the product library); events SECURITY_REFUSED and SECURITY_DIFFERS; counters PLAIN, NO_KEYS, REPLAY, AUTH. A case that needs protected sessions in a binary without the option or without the provider is skipped and counted so. Result with the option on against the corrected files (link repository, spec 10.3 "Failure of the crypto interface" and the changed cases of link#18): security.linkvec 196 cases, 196 passed; security_streaming.linkvec 2 cases, 2 passed. The corrected text needed no change of the core; the case secure_retransmit_responder_message_2 (a SETUP sealed at counter 0, again at counter 1 at 6000 ms, PACKETS_OUT=7, RETRANSMITS=2) ran for the first time here and passed.
4. Negative tests of this repository on `pair.h` (two links and a wire that the test can change): wrong key, every HELLO byte of either side, every byte of both SECURE messages, cleared SECURE bit and removed SECURE messages (10.6), all-zero or failing X25519 result, no key, the unit floor (40 and 41), required against off; SEALED packets that are copied, reordered, changed byte by byte, plain, before the keys, or from another session (`neg_handshake_test`, `neg_sealed_test`); the capabilities byte of the HELLO of a required and of an off side (`hello_caps_test`); the failure of the crypto interface of spec 10.3 (`neg_failure_test`, `neg_fault_test`). Checked by taking a check out of the code: the replay check, the all-zero check and the UNSUPPORTED status of a crypto failure each made a test fail.
5. Size and stack with the option on and off: section 7.
6. The C++ layer (`link/tests/cpp/api/security_test.cc`, memory pair and the test provider): `Config::security` (crypto interface, key lookup, key_id) with `Limits::secure`, which reserves the buffer of SEALED packets (`sec_scratch_bytes`, no byte when off). A link that is asked to protect and cannot (no crypto interface, `Limits::secure` without a Config that asks or the reverse, a refused enable, a build without the option) is not initialised: `status()` is not Ok and every call is refused, so it never runs plain. Events `Ev::SecurityRefused` and `Ev::SecurityDiffers`, and the values `Lost` (cause Security) and `Refusal` of `Event`. Six tests: two protected links open and no packet but HELLO, SECURE and channel 0 ACKs travels plain, a wrong key (AUTH at both), an unprotected peer (SECURITY_DIFFERS), the refusals as C++ values, the requests that cannot be kept, a failed seal.
7. Interop (`link/tests/interop`, README "Protected peers"): two C peers with a pre-shared key run lockstep mild, harsh and reorder-heavy with restarts, the streaming scenarios and a long streaming run; a wrong key and one side off never open, and a lockstep run in those cases fails. Units of 64 bytes or more (the floor is 41). Go, Rust and Kotlin peers and the real-time profile over UDP are not run protected.

## 10. Not done in this package

The drivers, the Kotlin runtime, key storage, key rotation, a security budget in `checks.conf` (proposed in the lead's folder, not set), protected runs against the Go, Rust and Kotlin peers and over UDP, and any claim that the result is secure.
