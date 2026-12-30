// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/bluetooth/btstack/db_encrypted.c Optional: BTstack's own
   licence forbids commercial use without an agreement with its authors and the Pico SDK's
   licence for the radio allows it on Pico W family boards only; nothing of either is
   copied here. The attribute table of the service of Link with WRITE_ENCRYPTED on both
   characteristics (and so on the CCC the tool adds), from link_service_encrypted.gatt.
   @ingroup link_stacks */
#include "link_service_encrypted.h"

#include "link/platforms/stacks/bluetooth/btstack/state.h"

const uint8_t *tpp_btstack_db_encrypted(void) {
    return profile_data;
}
