// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/bluetooth/nimble/layout.h
 * The parts of the NimBLE port that need no NimBLE (api.md section 7.1), so that a
 * computer can test them: the meaning of the codes that NimBLE's calls return. The bytes
 * of the advertising data, the UUIDs and the arithmetic of the MTU are the Bluetooth
 * driver's (link/drivers/bluetooth/layout.h), which this header includes. Plain functions
 * of their arguments: no state, no allocation, no call into the stack.
 * @ingroup link_stacks */
#ifndef TPP_LINK_PLATFORMS_STACKS_BLUETOOTH_NIMBLE_LAYOUT_H_
#define TPP_LINK_PLATFORMS_STACKS_BLUETOOTH_NIMBLE_LAYOUT_H_

#include <stdint.h>

#include "link/drivers/bluetooth/layout.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The values of NimBLE's BLE_HS_E* codes that tpp_nimble_notified and
 * tpp_nimble_terminated tell apart (host/ble_hs.h; the port static-asserts them). */
enum {
    TPP_NIMBLE_E_EAGAIN = 1,      /**< BLE_HS_EAGAIN */
    TPP_NIMBLE_E_EALREADY = 2,    /**< BLE_HS_EALREADY */
    TPP_NIMBLE_E_ENOMEM = 6,      /**< BLE_HS_ENOMEM */
    TPP_NIMBLE_E_ENOTCONN = 7,    /**< BLE_HS_ENOTCONN */
    TPP_NIMBLE_E_EBUSY = 15,      /**< BLE_HS_EBUSY */
    TPP_NIMBLE_E_ENOMEM_EVT = 20, /**< BLE_HS_ENOMEM_EVT */
    TPP_NIMBLE_E_ESTALLED = 31    /**< BLE_HS_ESTALLED */
};

/**
 * The value of a NOTIFIED record for the code that ble_gatts_notify_custom returned: 0
 * for 0; TPP_LINK_E_WOULD_BLOCK for a code that means "no buffer now" (EAGAIN, ENOMEM,
 * EBUSY, ENOMEM_EVT, ESTALLED); else TPP_LINK_E_IO.
 * @param rc the code that ble_gatts_notify_custom returned @return the value of the
 * NOTIFIED record, as above
 */
int32_t tpp_nimble_notified(int rc);

/**
 * A short name for the reason of a disconnect or the status of a connection attempt, as
 * NimBLE gives it: its host codes are below 0x100 and an HCI code of the Bluetooth Core
 * Specification (Vol 1, Part F) is 0x200 plus that code (BLE_HS_HCI_ERR). The ones that
 * explain most failed links have a phrase ("supervision timeout", "remote user
 * terminated", "pin or key missing", "mic failure"); 0 is "none"; any other is "other".
 * Never NULL: the result is a string literal, for a log line.
 * @param reason the reason or status, as NimBLE gives it @return the short name, a string
 * literal
 */
const char *tpp_nimble_reason_name(int reason);

/** What ble_gap_terminate's code means for tpp_bt_port_disconnect: OK for 0 and EALREADY
 * (it ends already), BAD_STATE for ENOTCONN, else IO.
 * @param rc the code that ble_gap_terminate returned @return TPP_LINK_OK,
 * TPP_LINK_E_BAD_STATE or TPP_LINK_E_IO, as above */
int32_t tpp_nimble_terminated(int rc);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_PLATFORMS_STACKS_BLUETOOTH_NIMBLE_LAYOUT_H_ */
