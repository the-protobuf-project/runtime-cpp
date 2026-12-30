// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/examples/starter/report.h What the starter's programs say, as the lines of
   the transcript that the tests read ("device: ..."): the two hooks of device_config.
   They print with printf, so they are for a computer and for a board with a console; the
   device itself prints nothing. @ingroup link_examples */
#ifndef STARTER_REPORT_H
#define STARTER_REPORT_H
#include "device.h"

/** The application's own event hook (device_config.on_event): prints the session events
 * (open with the names both sides agree on, lost) and the calls that ended. */
void report_event(void *user, const tpp_link_event *e);

/** The hook of what the device does (device_config.on_note): one line for each note. */
void report_note(void *user, const device_note *n);
#endif
