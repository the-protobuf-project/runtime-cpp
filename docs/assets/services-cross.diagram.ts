// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

// The mixed test's picture: a C device with a Kotlin host, and a Kotlin device with a C host, over UDP.

import { box, boxWidth, INK, line, svg, zone } from "./kit/diagram.ts";

type Item = [name: string, note: string];
const c: Item[] = [
  ["thermo_dev.c", "device, two services on a hub"],
  ["thermo_host.c", "host, a state machine"],
];
const k: Item[] = [
  ["HostProgram.kt", "host, runtime-kotlin"],
  ["DeviceProgram.kt", "device, runtime-kotlin"],
];
const w = (items: Item[]) => Math.max(...items.map(([n, o]) => boxWidth(n, o)));
const cw = w(c);
const kw = w(k);
const gap = 300;
const zc = 20;
const zk = zc + cw + 40 + gap;
const rows = [90, 190];
// the arrows between the zones, one row per pair
const x1 = zc + 20 + cw;
const x2 = zk + 20;

export default svg(
  zk + kw + 40 + 20,
  250,
  "A C device and a Kotlin host, and a Kotlin device and a C host, talk over UDP on 127.0.0.1 from the generated services of one case.",
  zone(zc, 20, cw + 40, 210, "runtime-cpp, C") +
    zone(zk, 20, kw + 40, 210, "runtime-kotlin") +
    box(zc + 20, rows[0] - 28, cw, INK, c[0][0], c[0][1]) +
    box(zc + 20, rows[1] - 28, cw, INK, c[1][0], c[1][1]) +
    box(zk + 20, rows[0] - 28, kw, INK, k[0][0], k[0][1]) +
    box(zk + 20, rows[1] - 28, kw, INK, k[1][0], k[1][1]) +
    line(x2, rows[0] - 8, x1 + 2, rows[0] - 8, "calls") +
    line(x1, rows[0] + 8, x2 - 2, rows[0] + 8, "readings, replies", { labelY: rows[0] + 26 }) +
    line(x1, rows[1] - 8, x2 - 2, rows[1] - 8, "calls", { labelX: (x1 + x2) / 2 }) +
    line(x2, rows[1] + 8, x1 + 2, rows[1] + 8, "readings, replies", { labelY: rows[1] + 26 }),
);
