// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

// The starter's picture: one proto makes the service API and the messages, the C and the C++ device join them, and the builds run them.

import { box, boxWidth, INK, line, SOURCE, svg } from "./kit/diagram.ts";

type Item = [name: string, note: string];
const made: Item[] = [
  ["thermo.service.{h,hpp}", "protoc-gen-link: API and table"],
  ["thermo.pb.h", "nanopb: the messages"],
];
const devices: Item[] = [
  ["device.c", "C: ring, publish, serve"],
  ["device.hpp", "C++: the same behaviour"],
];
const builds: Item[] = [
  ["starter_device", "device.c on a computer, UDP"],
  ["esp32s3", "firmware: Bluetooth or UDP"],
  ["starter_device_cpp", "device.hpp on a computer, UDP"],
];
const w = (items: Item[]) => Math.max(...items.map(([n, o]) => boxWidth(n, o)));
const gap = 56;
const proto = boxWidth("thermo.proto", "the schema you author");
const mw = w(made);
const dw = w(devices);
const bw = w(builds);
const mx = 20 + proto + gap;
const dx = mx + mw + gap;
const bx = dx + dw + gap;
const mid = 130;
const my = [mid - 45, mid + 45];
const by = [mid - 90, mid, mid + 90];

export default svg(
  bx + bw + 20,
  mid + 140,
  "One thermo.proto makes the service API with protoc-gen-link and the messages with nanopb; the C device and the C++ device join them, and each runs on a computer or as ESP32-S3 firmware.",
  box(20, mid - 28, proto, SOURCE, "thermo.proto", "the schema you author") +
    made.map(([n, o], i) =>
      line(20 + proto, mid, mx - 2, my[i]) +
        box(mx, my[i] - 28, mw, INK, n, o) +
        devices.map((_, j) => line(mx + mw, my[i], dx - 2, my[j])).join("")
    ).join("") +
    devices.map(([n, o], j) => box(dx, my[j] - 28, dw, INK, n, o)).join("") +
    line(dx + dw, my[0], bx - 2, by[0]) +
    line(dx + dw, my[0], bx - 2, by[1]) +
    line(dx + dw, my[1], bx - 2, by[1]) +
    line(dx + dw, my[1], bx - 2, by[2]) +
    builds.map(([n, o], i) => box(bx, by[i] - 28, bw, INK, n, o)).join(""),
);
