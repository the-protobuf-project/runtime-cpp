// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

// The life of the firmware: six states, and what moves between them.
import { box, INK, line, svg, text } from "./kit/diagram.ts";

export default svg(
  1060,
  330,
  "The life states: Boot goes to Check, Check to LinkWait, LinkWait to Running; Running and LinkLost swap with the link; Boot or Check can end in Safe, which only a restart leaves.",
  box(20, 40, 170, INK, "Boot") +
    line(190, 68, 288, 68) +
    box(290, 40, 170, INK, "Check") +
    line(460, 68, 558, 68) +
    box(560, 40, 170, INK, "LinkWait") +
    line(730, 68, 828, 68, "link open", { labelY: 58 }) +
    box(830, 40, 170, INK, "Running") +
    line(870, 96, 870, 200, "link lost", { labelX: 810, labelY: 154 }) +
    line(960, 200, 960, 96, "link open", { dash: true, labelX: 1010, labelY: 154 }) +
    box(830, 200, 170, INK, "LinkLost") +
    line(105, 96, 200, 200, "3 crashes", { labelX: 70, labelY: 160 }) +
    line(375, 96, 280, 200, "storage broken", { labelX: 410, labelY: 160 }) +
    box(135, 200, 210, INK, "Safe", "outputs safe, link answers") +
    text(20, 300, "Every state goes to Boot by a restart. Safe leaves only by a restart. Unclaimed and Updating come in later builds.", "note", "start"),
);
