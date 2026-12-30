// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

// The adapter's picture: the generated service API takes a codec; this folder makes one from nanopb's two functions.

import { box, boxWidth, INK, line, svg, zone } from "./kit/diagram.ts";

const gap = 56;
const gen = boxWidth("thermo.service.{h,hpp}", "generated, takes a codec");
const adapters: [string, string][] = [
  ["tpp/link/nanopb.h", "C11: tpp_link_codec"],
  ["tpp/link/nanopb.hpp", "C++20: CodecFor<Msg>"],
];
const aw = Math.max(...adapters.map(([n, o]) => boxWidth(n, o)));
const nano = boxWidth("pb_encode, pb_decode", "nanopb 0.4, zlib licence");
const zx = 20 + gen + gap + aw + gap;
const zw = nano + 40;
const ax = 20 + gen + gap;
const mid = 128;
const ay = [mid - 50, mid + 50];

export default svg(
  zx + zw + 20,
  mid + 124,
  "The generated service API takes a codec; the adapter makes one from nanopb's pb_encode and pb_decode, and nanopb stays outside the repository.",
  zone(zx, 24, zw, 208, "not in this repository") +
    box(20, mid - 28, gen, INK, "thermo.service.{h,hpp}", "generated, takes a codec") +
    adapters.map(([n, o], i) =>
      line(20 + gen, mid, ax - 2, ay[i]) + box(ax, ay[i] - 28, aw, INK, n, o) + line(ax + aw, ay[i], zx + 18, mid)
    ).join("") +
    box(zx + 20, mid - 28, nano, INK, "pb_encode, pb_decode", "nanopb 0.4, zlib licence"),
);
