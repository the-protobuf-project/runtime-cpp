// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/bluetooth/btstack/db_plain.c Optional: BTstack's own
   licence forbids commercial use without an agreement with its authors and the Pico SDK's
   licence for the radio allows it on Pico W family boards only; nothing of either is
   copied here. The attribute table of the service of Link, as BTstack's tool compiles it
   from link_service.gatt (the generated header is in the build folder, not in this
   repository). @ingroup link_stacks */
#include "link_service.h"

#include "link/platforms/stacks/bluetooth/btstack/state.h"

const uint8_t *tpp_btstack_db_plain(void) {
    return profile_data;
}
