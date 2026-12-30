// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

// The platform README's picture: the same application and driver source on every board; the build picks three parts.

import { box, boxWidth, INK, line, SOURCE, svg, zone } from "./kit/diagram.ts";

type Item = [name: string, note: string];
const parts: Item[] = [
  ["os", "a clock and a signal"],
  ["stacks", "sockets, UART, Bluetooth"],
  ["boards", "pins, the nonce, build files"],
];
const gap = 50;
const pw = Math.max(...parts.map(([n, o]) => boxWidth(n, o)));
const app = boxWidth("your code", "knows no board");
const core = boxWidth("link core", "and the conn layer");
const drv = boxWidth("drivers", "udp, serial, memory, bluetooth");
const z1 = 20;
const ax = z1 + 20;
const cx = ax + app + gap;
const dx = cx + core + gap;
const z1w = dx + drv + 20 - z1;
const z2 = z1 + z1w + 40;
const px = z2 + 20;
const z2w = pw + 40;
const mid = 170;
const py = [mid - 70, mid, mid + 70];

export default svg(
  z2 + z2w + 20,
  mid + 140,
  "Your code, the core and the drivers are the same on every board; the build picks the OS port, the stack ports and the board.",
  zone(z1, 20, z1w, 270, "the same on every board") +
    zone(z2, 20, z2w, 270, "chosen by the build") +
    box(ax, mid - 28, app, INK, "your code", "knows no board") +
    line(ax + app, mid, cx - 2, mid) +
    box(cx, mid - 28, core, SOURCE, "link core", "and the conn layer") +
    line(cx + core, mid, dx - 2, mid) +
    box(dx, mid - 28, drv, INK, "drivers", "udp, serial, memory, bluetooth") +
    parts.map(([n, o], i) => line(dx + drv, mid, px - 2, py[i]) + box(px, py[i] - 28, pw, INK, n, o)).join(""),
);
