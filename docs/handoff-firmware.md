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
