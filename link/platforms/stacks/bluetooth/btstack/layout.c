// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/bluetooth/btstack/layout.c The status codes of BTstack as
 * the port reads them; see layout.h. The bytes and the arithmetic are the Bluetooth
 * driver's (link/drivers/bluetooth/layout.c). @ingroup link_stacks */
#include "link/platforms/stacks/bluetooth/btstack/layout.h"

#include "tpp/link/codes.h"

int32_t tpp_btstack_notified(uint32_t status) {
    static const int32_t busy[] = {
        TPP_BTSTACK_S_BUSY, TPP_BTSTACK_S_ALLOC_FAILED, TPP_BTSTACK_S_ACL_BUFFERS_FULL,
        TPP_BTSTACK_S_CONTROLLER_BUSY, TPP_BTSTACK_S_MEMORY_CAPACITY};
    return status > 0x7fffffffu
               ? TPP_LINK_E_IO
               : tpp_bt_notified((int32_t)status, busy,
                                 (uint32_t)(sizeof busy / sizeof busy[0]));
}

int32_t tpp_btstack_requested(uint32_t status) {
    if (status == 0u) {
        return TPP_LINK_OK;
    }
    return (status == TPP_BTSTACK_S_UNKNOWN_CONNECTION ||
            status == TPP_BTSTACK_S_COMMAND_DISALLOWED)
               ? TPP_LINK_E_BAD_STATE
               : TPP_LINK_E_IO;
}
