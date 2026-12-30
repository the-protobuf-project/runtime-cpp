<!-- SPDX-FileCopyrightText: 2026 The Protobuf Project authors -->
<!-- SPDX-License-Identifier: Apache-2.0 -->
# Hand-off to the Link run

What runtime-cpp needs from the Link repository (the spec, protoc-gen-link, the vectors), written by runtime-cpp#33. This run does not change the Link
spec; each item here is for the Link run to decide. The sections grow with each phase of #33.

## protoc-gen-link writes the SPDX lines of its source

Every hand-written file of runtime-cpp starts with two lines (Phase 2b of #33, checked by `tools/check_spdx.sh` in Bazel, CMake and CI):

```text
// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

```

The files that protoc-gen-link writes cannot get them by hand: a test compares them with the generator's output byte for byte. They carry the
licence through a path of `REUSE.toml` instead, until the generator writes the lines:

- every `golden/` folder (`**/golden/**`): `link/examples/starter/golden`, `link/examples/starter/cpp/golden`, `link/adapters/nanopb/tests/golden`,
  `link/tests/services_cross/golden`, `updates/golden` and `updates/onelink/golden`;
- `link/tests/service/acme.table.hpp` and `link/tests/service/acme/**/*.service.hpp`;
- `firmware/testing/fixture/fwtest.table.hpp` and `firmware/testing/fixture/fwtest/v1/*.service.hpp` (made by `firmware/testing/fixture/gen.sh`).

What is asked of protoc-gen-link:

1. Copy the `SPDX-FileCopyrightText` and `SPDX-License-Identifier` lines of the source `.proto` (its leading comments, before `syntax`) into the top of each
   file it writes, in that file's comment (`//` for C and C++), before the `@file` block. A file made from several protos gets the lines of each, once.
2. Write nothing when the proto has none: the licence of the output is the licence of its input, and the generator must not invent one.
3. Then runtime-cpp regenerates its golden copies and fixtures and takes their paths out of `REUSE.toml`.

The protos of runtime-cpp already carry the lines, so the regenerated files will have them.

## The reason of a failure (link#14)

runtime-cpp now names the statuses 5, 7, 11 and 16 (`TPP_LINK_STATUS_NOT_FOUND`, `_PERMISSION_DENIED`, `_OUT_OF_RANGE`, `_UNAUTHENTICATED`; `Rpc::NotFound`,
...) and sends a short reason with a failure: `Reply::fail(status, reason)` puts at most 64 bytes (`TPP_LINK_MAX_REASON`) of UTF-8 text in the REPLY's
detail, and the caller reads `Outcome::reason()`. Detail longer than 64 bytes is not taken as a reason. No byte on the wire changed: spec.md section 7.1
already allows a callee any status 0..16 and an "optional error detail" with a failure. What is asked of the spec:

1. Say what the detail is: short UTF-8 text for people (this choice), or a message such as google.rpc.Status. Every runtime must read it the same way.
2. Give its limit (64 bytes here), and what a receiver does with a longer one.
3. A reply stream ends with the REPLY too, so its detail can carry a reason; the C++ caller of a stream is given only the status today.

## Outside both runs: the diagram kit

`docs/assets/kit/diagram.ts` (234 lines) and `render.ts` are copied from the kit of The Protobuf Project and not edited here
(`docs/assets/kit/README.md`). They are in `REUSE.toml` and left out of the line-limit check. The kit should take its SPDX lines and the split of
`diagram.ts` where it lives; the copy here follows.
