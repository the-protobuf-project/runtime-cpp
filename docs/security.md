# Link security in the C core: design note

Status: design of runtime-cpp#15 (spec side: link#18), written 2026-12-28. The code follows this note step by step; where the code differs, the note is changed in the same commit.

**An independent review is needed before a product relies on any of this** (spec.md section 10, first paragraph). Nothing here has had one, and nothing in this repository is called secure. What is Link's own and needs the review first: the prologue, the SEALED packet, the replay window, the plain packets of the handshake, and the glue of the state machine below.

## 1. Rules of this work

- Link writes no cryptography. X25519, ChaCha20-Poly1305, SHA-256, HMAC-SHA-256 and the random generator are called through `tpp_link_crypto` (`tpp/link/security.h`), a struct of function pointers with `struct_size`, in the style of `tpp_link_conn_hooks`. The core holds the Noise state machine and Link's framing of spec.md section 10, nothing else.
- Off by default. The option is `--//link:security=true` (`TPP_LINK_SECURITY`, CMake `TPP_LINK_SECURITY`), declared like `streaming`. Without it every new file is empty (one `#if` around the whole file), every hook in an old file is inside `#if TPP_LINK_SECURITY`, and `tools/size_report.sh` gives the numbers it gave before (cortex_m4 21,495 bytes of text).
- Never plain by accident. A required side never sends or accepts a plain SETUP, message, PING or CLOSE (spec.md 3.7). A build without the option has no way to become required: `tpp_link_security_enable` is not defined there, so a program that calls it does not link. A required side whose crypto interface fails does not fall back to plain: it refuses (section 7) or loses the session.
- Keys: the application supplies them (`key_for`); Link stores none and logs none. The 32-byte pre-shared key is read when it is mixed in and wiped at once. No key storage design beyond spec.md 10.4.

## 2. The build option and the files

| Part | Where |
|---|---|
| Public header: crypto interface, security config, events, two calls | `link/include/tpp/link/security.h` |
| Noise handshake object (symmetric state, 4 messages, Split) | `link/src/tpp/link/security/noise*.c`, `noise.h` |
| Link's framing: prologue, SECURE messages, SEALED packet, replay window | `link/src/tpp/link/security/` (`prologue.c`, `handshake.c`, `seal.c`, `replay.c`) |
| State | `struct tpp_link` gets one member `sec` under `#if` (state.h) |
| Hooks in the old files, each inside `#if TPP_LINK_SECURITY` | receive.c, scheduler.c, hello*.c, setup*.c, rx_*.c, chan_*.c, report.c, events.h |
| Test provider (host only) | `link/tests/security/provider/` over Mbed TLS, found through `TPP_MBEDTLS_DIR` |

Layering: the security library depends on data, events, packet and state; session and io depend on it. The data layer never calls the security library; it reads fields of `l->sec` through inline helpers (for example the packet size). A step that needs the session (queue the SETUP) is done by the caller in the session or io library after the security call returns.

## 3. The crypto interface

Members (all required; `tpp_link_security_enable` refuses a NULL one): `keypair`, `dh`, `hash`, `hmac`, `seal`, `open`, `equal`, `wipe`. Results: `TPP_LINK_CRYPTO_OK`, `_E_FAIL`, `_E_AUTH` (open: the tag failed), `_E_REJECTED` (dh: the library refused the point).

- `keypair` draws from the platform's cryptographic generator and returns the private and the public X25519 value. It is the only place randomness enters, so a build or platform without a generator has no `keypair` and cannot enable security (spec.md 10.2). A test harness returns fixed pairs through it (the `ephemeral` steps of the vectors).
- `hash` and `hmac` take two input parts (`a`, `b`) so that `h || data` and `T(n) || n` need no copy buffer. `hmac` takes any key length (RFC 4231 has long keys); Noise always passes 32.
- `seal` and `open` are ChaCha20-Poly1305 with a 12-byte nonce given by the core (4 zero bytes, then the counter, 64 bits little-endian) and any associated data (the handshake hash, or empty for packets). `in` and `out` may be one buffer: SEALED packets are encrypted in place.
- `equal` is constant time. `wipe` cannot be optimised away. The core zero-checks the X25519 result itself, with `equal`, because libraries differ (spec.md 10.3).

## 4. What the application supplies

`tpp_link_security`: the crypto interface (it must outlive the link), `key_for(user, key_id, key[32])`, the `key_id` of its own handshakes (0..255), and a scratch buffer.

The scratch buffer is not in the spec. A SEALED packet is decrypted into a buffer that is not the caller's `const` input, and the inner packet is parsed from there. The size is `max_packet - 21` bytes of the link's own max_packet. Spec.md 10.9 estimates about 230 bytes more per link and counts no such buffer. A buffer that the application gives at enable time keeps the state block, its layout and the config struct as they are. Proposed change: .scratch/lead/spec10/ (file 1).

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

`tpp_link_sec`, 32-bit target (computed by a static assert in the code): crypto, key_for and user pointers (12), scratch pointer (4), key_id, flags, role and status bytes, the two raw HELLO bytes (8), send counter and replay hi (8), replay map (8), then one union: the handshake (h, ck, k, e, re, 161 bytes) or the two cipher keys (64 bytes). Measured (clang, armv7m): `tpp_link_sec` is 212 bytes and the state of a link with counters is 228 bytes larger with the option (704 to 932 for 4 channels, 2 and 2 slots, 4 calls); spec.md 10.9 says about 230 plus 16 for the counters, so this is below it. The scratch buffer (max_packet - 21) is the application's. Code, GCC 13.2 at -Os on Cortex-M4: 21,495 bytes with the option off (unchanged by this work) and 26,398 with it on: 4,903 more, of which 4,321 are the files of the library and 582 the hooks in the core; spec.md 10.9 estimates 2 to 3 KB, so the estimate was low by about 2 KB, and the whole-core budget of 24,576 does not hold with the option on (the report says OVER BUDGET; no security budget is in `checks.conf`, that is for the project to decide). Stack (stack_report.sh --cross cortex_m4, callbacks left out): 532 bytes with the option off, 904 with it on, deepest path `receive` through `sec_deliver` (240, the handshake locals inlined into it), `noise_write2`, `mix_dh`, `noise_mix_key` and `hkdf`; the budget of 576 does not hold with the option on either, and the library's own stack during X25519 comes on top (spec.md 13).

## 8. Error codes

Noise object: `TPP_LINK_NOISE_OK`, `_E_ARG`, `_E_CRYPTO`, `_E_AUTH`. E_AUTH is a failed tag, a rejected point or an all-zero X25519 result; the SECURE message is answered AUTH (status 8, counted in AUTH). E_CRYPTO (the interface failed, for example the random source) is not specified by spec.md; the core treats it as a side that cannot do the suite: refusal with status UNSUPPORTED, nothing plain. Proposed clarification: .scratch/lead/spec10/ (file 2). A crypto failure in `seal` of a packet loses the session (cause SECURITY).

## 9. Test plan and what ran (2026-12-28)

1. Primitives through the interface against RFC 7748 (X25519), RFC 8439 (ChaCha20-Poly1305), SHA-256 (FIPS 180 vectors in the library), RFC 4231 (HMAC-SHA-256) and RFC 5869 (HKDF, built by the core's own HKDF from the interface HMAC and compared). Provider: Mbed TLS 3.6 from `TPP_MBEDTLS_DIR`, not vendored; without the variable the tests are skipped with one message.
2. The Noise object against every entry of `vectors/noise` (messages 1 and 2 byte for byte, the handshake hash, the four transport messages) before any Link code uses it.
3. The vector runner runs `security.linkvec` and `security_streaming.linkvec` (189 cases need `security=required`): new link keys `security`, `key_id`, `keys`; steps `ephemeral` and `send_counter` (a test-only hook, `link/tests/security/counter_hook.h`, not in the product library); events SECURITY_REFUSED and SECURITY_DIFFERS; counters PLAIN, NO_KEYS, REPLAY, AUTH. The summary line of every file is "cases, passed, failed, skipped"; a case that needs protected sessions in a binary without the option or without the provider is skipped and counted so. Result with the option on: security.linkvec 196 cases, 188 passed, 8 failed; security_streaming.linkvec 2 cases, 2 passed. The 8 failures are errors of the vectors, not of the core: with the changes of .scratch/lead/spec10/ files 3 to 6 applied to a copy, all 196 pass. Until the spec worker applies them `vec_security` is red.
4. Negative tests of this repository (`link/tests/security/neg_handshake_test.cc`, `neg_sealed_test.cc`, on `pair.h`: two links and a wire that the test can change): wrong key, every HELLO byte of either side, every byte of both SECURE messages, cleared SECURE bit and removed SECURE messages (10.6), all-zero X25519 result at either side and at both, failing library, no key, the unit floor (40 and 41), required against off, and SEALED packets that are copied, reordered, changed byte by byte, plain, before the keys, or from another session. Checked by taking a check out of the code: the replay check and the all-zero check each made a test fail.
5. Size and stack with the option on and off: section 7.

## 10. Not done in this package

The C++ layer, the drivers, the Kotlin runtime, key storage, key rotation, a security budget in `checks.conf`, and any claim that the result is secure.
