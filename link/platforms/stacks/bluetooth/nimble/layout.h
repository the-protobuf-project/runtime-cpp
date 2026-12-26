/**
 * @file layout.h
 * The parts of the NimBLE port that need no NimBLE (api.md section 7.1), so that a computer can test them: the meaning of the codes that NimBLE's calls return.
 * The bytes of the advertising data, the UUIDs and the arithmetic of the MTU are the Bluetooth driver's (link/drivers/bluetooth/layout.h), which this header includes.
 * Plain functions of their arguments: no state, no allocation, no call into the stack.
 */
#ifndef TPP_LINK_PLATFORMS_STACKS_BLUETOOTH_NIMBLE_LAYOUT_H_
#define TPP_LINK_PLATFORMS_STACKS_BLUETOOTH_NIMBLE_LAYOUT_H_

#include <stdint.h>

#include "link/drivers/bluetooth/layout.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The values of NimBLE's BLE_HS_E* codes that tpp_nimble_notified and tpp_nimble_terminated tell apart (host/ble_hs.h; the port static-asserts them). */
enum {
    TPP_NIMBLE_E_EAGAIN = 1,    /**< BLE_HS_EAGAIN */
    TPP_NIMBLE_E_EALREADY = 2,  /**< BLE_HS_EALREADY */
    TPP_NIMBLE_E_ENOMEM = 6,    /**< BLE_HS_ENOMEM */
    TPP_NIMBLE_E_ENOTCONN = 7,  /**< BLE_HS_ENOTCONN */
    TPP_NIMBLE_E_EBUSY = 15,    /**< BLE_HS_EBUSY */
    TPP_NIMBLE_E_ENOMEM_EVT = 20,  /**< BLE_HS_ENOMEM_EVT */
    TPP_NIMBLE_E_ESTALLED = 31  /**< BLE_HS_ESTALLED */
};

/**
 * The value of a NOTIFIED record for the code that ble_gatts_notify_custom returned: 0 for 0; TPP_LINK_E_WOULD_BLOCK for a code that means "no buffer now"
 * (EAGAIN, ENOMEM, EBUSY, ENOMEM_EVT, ESTALLED); else TPP_LINK_E_IO.
 */
int32_t tpp_nimble_notified(int rc);

/** What ble_gap_terminate's code means for tpp_bt_port_disconnect: OK for 0 and EALREADY (it ends already), BAD_STATE for ENOTCONN, else IO. */
int32_t tpp_nimble_terminated(int rc);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_PLATFORMS_STACKS_BLUETOOTH_NIMBLE_LAYOUT_H_ */
