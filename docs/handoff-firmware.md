<!-- SPDX-FileCopyrightText: 2026 The Protobuf Project authors -->
<!-- SPDX-License-Identifier: Apache-2.0 -->
# Hand-off to the firmware run

What the firmware side (protoc-gen-firmware, firmware#66 and the issues after it) needs to know from runtime-cpp#33. The sections grow with each phase
of #33.

## protoc-gen-firmware writes the SPDX lines of its source

Every hand-written file of runtime-cpp starts with two lines (Phase 2b of #33, checked by `tools/check_spdx.sh` in Bazel, CMake and CI):

```text
// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

```

A file that a generator writes cannot get them by hand. What is asked of protoc-gen-firmware, as of protoc-gen-link (`docs/handoff-link.md`):

1. Copy the `SPDX-FileCopyrightText` and `SPDX-License-Identifier` lines of the source `.proto` (and of `firmware.yaml`, when it has them) into the top of
   each file it writes (the device tables, `gen/host/NAME.c` and the others), in that file's comment, before the `@file` block. A file made from several
   inputs gets the lines of each, once.
2. Write nothing when the input has none: the generator must not invent a licence.
3. Until it does, a generated file that is committed to this repository needs a path in `REUSE.toml` (as `**/golden/**` and the fixtures of
   `firmware/testing/fixture` have now), or `tools/check_spdx.sh` fails.
4. Write a one-sentence comment above each file-local function of a generated `.c` or `.cpp` (a `static` one, or one in an anonymous namespace):
   `tools/check_source_docs.sh` asks it of every source file outside `golden/` (no generated source is committed outside `golden/` yet).

## A server with checks before each call (runtime-cpp#28)

`tpp::fw::Server<MaxChecks>` (`firmware/app/include/tpp/firmware/app/server.hpp`) serves the unary methods of a generated service through a fixed chain of
checks, with no heap. For firmware#66, a generated base writes, for each method:

1. A `constexpr tpp::fw::MethodDesc`: the method id of `link.lock`, the full name, the feature bits (J1, #29; 0 means always) and the least role (E4; 0 means
   anyone).
2. One `server.serve(service.Method(), kMethodDesc, hook)`, where the hook is a small lambda over the application, such as
   `[app](const Req& q, Rep& r) { return app->Method(q, r); }`. The concept `UnaryHook` says what a hook must be, and the compiler names it when one is not.

The chain starts with `tpp::fw::LifeCheck`, which gives the answers that `AppBase::answer` gives. The feature check (J2) and the role check (E4) are added
after it when they exist. `AppBase::answer` stays, and takes its rule from the same `LifeAnswer`, so nothing breaks before firmware#67 moves the bases over.
Streams are not served by the server yet: they need the chain at the start of the call and an answer for a stream refused after it started.
