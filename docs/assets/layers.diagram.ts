// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

// The layers of the link member: your code on the C++ or the C API, one core, any of six drivers.

import { box, boxWidth, INK, line, SOURCE, svg } from "./kit/diagram.ts";

type Item = [name: string, note: string];
const apis: Item[] = [
  ["tpp/link.hpp", "C++20, typed, header-only"],
  ["tpp/link.h", "C11, for any language"],
];
const drivers: Item[] = [
  ["udp", "one peer, IPv4"],
  ["serial", "a tty or a pty"],
  ["bluetooth", "peripheral, on a board"],
  ["mqtt", "MQTT 5, via a broker"],
  ["can", "classic and FD, ISO-TP"],
  ["memory", "a pair, for tests"],
];

const gap = 40;
const mid = 208;
const widest = (items: Item[]) => Math.max(...items.map(([n, o]) => boxWidth(n, o)));
const app = boxWidth("your code", "or generated code");
const aw = widest(apis);
const core = boxWidth("link core", "C, no heap, no clock");
const dw = widest(drivers);
const ax = 20 + app + gap;
const cx = ax + aw + gap;
const dx = cx + core + gap;
const ay = [mid - 50, mid + 50];
const dy = drivers.map((_, i) => mid - 175 + i * 70);

export default svg(
  dx + dw + 20,
  mid + 175 + 28 + 20,
  "Your code calls the C++ or the C API. Both sit on one C core, whose bytes go over the UDP, serial, Bluetooth, MQTT, CAN or memory driver.",
  box(20, mid - 28, app, INK, "your code", "or generated code") +
    apis.map(([n, o], i) =>
      line(20 + app, mid, ax - 2, ay[i]) + box(ax, ay[i] - 28, aw, INK, n, o) + line(ax + aw, ay[i], cx - 2, mid)
    ).join("") +
    box(cx, mid - 28, core, SOURCE, "link core", "C, no heap, no clock") +
    drivers.map(([n, o], i) => line(cx + core, mid, dx - 2, dy[i]) + box(dx, dy[i] - 28, dw, INK, n, o)).join(""),
);
