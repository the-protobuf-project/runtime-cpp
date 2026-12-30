// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

// The README's picture of the two factories of a driver: Connect opens, Use borrows, both give one Connection.

import { box, boxWidth, INK, line, SOURCE, svg } from "./kit/diagram.ts";

const gap = 70;
const connect = boxWidth("Connect", "opens the transport and owns it");
const use = boxWidth("Use", "borrows what you hold, never closes it");
const fw = Math.max(connect, use);
const conn = boxWidth("Connection", "tpp_link_conn in C");
const loop = boxWidth("pump(now)", "one loop moves the bytes");
const x1 = 20;
const x2 = x1 + fw + gap;
const x3 = x2 + conn + gap;
const mid = 100;
const top = mid - 50;
const low = mid + 50;

export default svg(
  x3 + loop + 20,
  200,
  "Connect opens a transport and owns it, Use borrows one you hold, and both return the same Connection, which your loop pumps.",
  box(x1, top - 28, fw, INK, "Connect", "opens the transport and owns it") +
    box(x1, low - 28, fw, INK, "Use", "borrows what you hold, never closes it") +
    line(x1 + fw, top, x2 - 2, mid) +
    line(x1 + fw, low, x2 - 2, mid) +
    box(x2, mid - 28, conn, SOURCE, "Connection", "tpp_link_conn in C") +
    line(x2 + conn, mid, x3 - 2, mid) +
    box(x3, mid - 28, loop, INK, "pump(now)", "one loop moves the bytes"),
);
