// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/bluetooth/nimble/stack.h
 * The headers of NimBLE, ESP-IDF's controller and FreeRTOS that the sources of this
 * folder use, included in one place: some of NimBLE's inline functions do not pass
 * -Wconversion, which the sources of this port are held to, so the warning is switched
 * off for these headers and for nothing else.
 * @ingroup link_stacks */
#ifndef TPP_LINK_PLATFORMS_STACKS_BLUETOOTH_NIMBLE_STACK_H_
#define TPP_LINK_PLATFORMS_STACKS_BLUETOOTH_NIMBLE_STACK_H_

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wconversion"
#pragma GCC diagnostic ignored "-Wsign-conversion"

#include "esp_bt.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "host/ble_att.h"
#include "host/ble_gap.h"
#include "host/ble_gatt.h"
#include "host/ble_hs.h"
#include "host/ble_hs_id.h"
#include "host/ble_hs_mbuf.h"
#include "host/ble_l2cap.h"
#include "host/ble_uuid.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "os/os_mbuf.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

#pragma GCC diagnostic pop

#endif /* TPP_LINK_PLATFORMS_STACKS_BLUETOOTH_NIMBLE_STACK_H_ */
