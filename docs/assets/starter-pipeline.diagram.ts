// The starter's picture: one proto makes the service API and the messages, device.c joins them, and two builds run it.

import { box, boxWidth, INK, line, SOURCE, svg } from "./kit/diagram.ts";

type Item = [name: string, note: string];
const made: Item[] = [
  ["thermo.service.h", "protoc-gen-link: API and table"],
  ["thermo.pb.h", "nanopb: the messages"],
];
const builds: Item[] = [
  ["starter_device", "a computer, over UDP"],
  ["esp32s3", "firmware: Bluetooth or UDP"],
];
const w = (items: Item[]) => Math.max(...items.map(([n, o]) => boxWidth(n, o)));
const gap = 56;
const proto = boxWidth("thermo.proto", "the schema you author");
const mw = w(made);
const dev = boxWidth("device.c", "ring, publish, two members");
const bw = w(builds);
const mx = 20 + proto + gap;
const dx = mx + mw + gap;
const bx = dx + dev + gap;
const mid = 100;
const my = [mid - 50, mid + 50];

export default svg(
  bx + bw + 20,
  mid + 110,
  "One thermo.proto makes the service API with protoc-gen-link and the messages with nanopb; device.c joins them and runs on a computer or as ESP32-S3 firmware.",
  box(20, mid - 28, proto, SOURCE, "thermo.proto", "the schema you author") +
    made.map(([n, o], i) =>
      line(20 + proto, mid, mx - 2, my[i]) +
        box(mx, my[i] - 28, mw, INK, n, o) +
        line(mx + mw, my[i], dx - 2, mid)
    ).join("") +
    box(dx, mid - 28, dev, INK, "device.c", "ring, publish, two members") +
    builds.map(([n, o], i) => line(dx + dev, mid, bx - 2, my[i]) + box(bx, my[i] - 28, bw, INK, n, o)).join(""),
);
