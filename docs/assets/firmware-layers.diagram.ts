// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

// The layers of the firmware member of runtime-cpp. Calls go down only.
import { box, INK, line, svg, text, zone } from "./kit/diagram.ts";

export default svg(
  760,
  420,
  "The layers of the firmware library: the application calls the library tpp::fw, which uses parts and Link; parts call tpp/hw.h; tpp/hw.h is implemented by hw/sim or hw/esp-idf.",
  text(20, 24, "Calls go down only.", "note", "start") +
    box(20, 40, 420, INK, "application", "generated base, the owner's class") +
    line(230, 96, 230, 130) +
    box(20, 130, 420, INK, "tpp::fw", "runner, life, alarms, crash loop") +
    line(230, 186, 230, 220) +
    box(20, 220, 420, INK, "parts", "Led, RgbLed, Button") +
    line(230, 276, 230, 310) +
    box(20, 310, 420, INK, "tpp/hw.h", "C, 10 functions") +
    zone(500, 100, 240, 140, "Link, beside") +
    box(520, 150, 200, INK, "Connection", "the runner pumps it") +
    line(440, 158, 520, 178) +
    text(20, 410, "hw/sim on a computer; hw/esp-idf on the ESP32-S3.", "note", "start"),
);
