// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/bluetooth/btstack/layout.h
 * The parts of the BTstack port that need no BTstack (api.md section 7.1), so that a
 * computer can test them: the meaning of the status codes that BTstack's calls return.
 * The bytes of the advertising data, the UUIDs (BTstack's lookups take them most
 * significant byte first: tpp_bt_uuid_*_be), the arithmetic of the MTU and the decoding
 * of a Client Characteristic Configuration write are the Bluetooth driver's
 * (link/drivers/bluetooth/layout.h), which this header includes. Plain functions of their
 * arguments: no state, no allocation, no call into the stack.
 * @ingroup link_stacks */
#ifndef TPP_LINK_PLATFORMS_STACKS_BLUETOOTH_BTSTACK_LAYOUT_H_
#define TPP_LINK_PLATFORMS_STACKS_BLUETOOTH_BTSTACK_LAYOUT_H_

#include <stdint.h>

#include "link/drivers/bluetooth/layout.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The status codes of BTstack that tpp_btstack_notified and tpp_btstack_requested tell
 * apart (bluetooth.h; the port static-asserts them). */
enum {
    /// ERROR_CODE_UNKNOWN_CONNECTION_IDENTIFIER
    TPP_BTSTACK_S_UNKNOWN_CONNECTION = 0x02,
    TPP_BTSTACK_S_MEMORY_CAPACITY = 0x07,    /**< ERROR_CODE_MEMORY_CAPACITY_EXCEEDED */
    TPP_BTSTACK_S_COMMAND_DISALLOWED = 0x0c, /**< ERROR_CODE_COMMAND_DISALLOWED */
    TPP_BTSTACK_S_CONTROLLER_BUSY = 0x3a,    /**< ERROR_CODE_CONTROLLER_BUSY */
    TPP_BTSTACK_S_BUSY = 0x55,               /**< BTSTACK_BUSY */
    TPP_BTSTACK_S_ALLOC_FAILED = 0x56,       /**< BTSTACK_MEMORY_ALLOC_FAILED */
    TPP_BTSTACK_S_ACL_BUFFERS_FULL = 0x57    /**< BTSTACK_ACL_BUFFERS_FULL */
};

/**
 * The value of a NOTIFIED record for the status that att_server_notify returned: 0 for 0;
 * TPP_LINK_E_WOULD_BLOCK for a status that means "no buffer now" (BUSY, ALLOC_FAILED,
 * ACL_BUFFERS_FULL, CONTROLLER_BUSY, MEMORY_CAPACITY); else TPP_LINK_E_IO.
 * @param status the status that att_server_notify returned @return the value of the
 * NOTIFIED record, as above
 */
int32_t tpp_btstack_notified(uint32_t status);

/**
 * What the status of att_server_request_to_send_notification means for
 * tpp_bt_port_notify: OK for 0, BAD_STATE for an unknown connection or a request that is
 * pending already (nothing follows), else IO.
 * @param status the status that att_server_request_to_send_notification returned @return
 * TPP_LINK_OK, TPP_LINK_E_BAD_STATE or TPP_LINK_E_IO, as above
 */
int32_t tpp_btstack_requested(uint32_t status);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_PLATFORMS_STACKS_BLUETOOTH_BTSTACK_LAYOUT_H_ */
