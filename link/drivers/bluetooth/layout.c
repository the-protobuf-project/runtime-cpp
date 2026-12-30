// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/bluetooth/layout.c The parts of a Bluetooth port that need no
 * stack; see layout.h. Bytes follow the Bluetooth Core Specification 5.4, Vol 3, Part C,
 * section 11 (Advertising and Scan Response Data format). @ingroup link_bluetooth */
#include "link/drivers/bluetooth/layout.h"

#include <stddef.h>
#include <string.h>

#include "tpp/link/codes.h"

#define AD_FLAGS 0x01u /**< the AD type "Flags" */
#define AD_UUID128_COMPLETE \
    0x07u /**< the AD type "Complete List of 128-bit Service Class UUIDs" */
#define AD_NAME_COMPLETE 0x09u /**< the AD type "Complete Local Name" */
#define FLAGS_LE_GENERAL \
    0x06u /**< LE General Discoverable Mode (bit 1) and BR/EDR Not Supported (bit 2) */
#define ATT_HEADER \
    3u /**< the opcode and the handle of a notification, or of a write command */
#define MTU_DEFAULT \
    23u /**< the ATT MTU of a connection before the two sides agree on one */
#define MTU_LARGEST 517u /**< 514 + 3: the largest unit of port.h */
#define UNIT_MIN 20u     /**< the smallest unit: the default ATT MTU less the header */

const uint8_t tpp_bt_uuid_service[TPP_BT_UUID_BYTES] = {TPP_BT_UUID_SERVICE_LE};
const uint8_t tpp_bt_uuid_to_device[TPP_BT_UUID_BYTES] = {TPP_BT_UUID_TO_DEVICE_LE};
const uint8_t tpp_bt_uuid_from_device[TPP_BT_UUID_BYTES] = {TPP_BT_UUID_FROM_DEVICE_LE};
const uint8_t tpp_bt_uuid_service_be[TPP_BT_UUID_BYTES] = {
    0xe4, 0x11, 0x21, 0x12, 0xd5, 0x2a, 0x4a, 0xb3,
    0x91, 0x47, 0xe6, 0x35, 0x77, 0x8d, 0xed, 0x59};
const uint8_t tpp_bt_uuid_to_device_be[TPP_BT_UUID_BYTES] = {
    0xf3, 0x92, 0x55, 0x08, 0xcc, 0xe0, 0x4d, 0x66,
    0x94, 0xc5, 0x05, 0x3a, 0xb5, 0xb0, 0xaa, 0x8b};
const uint8_t tpp_bt_uuid_from_device_be[TPP_BT_UUID_BYTES] = {
    0x49, 0x16, 0x70, 0xc2, 0xb4, 0x84, 0x46, 0xec,
    0xa1, 0x0e, 0xb1, 0x52, 0xf4, 0x39, 0x15, 0x78};

uint32_t tpp_bt_adv_data(uint8_t out[TPP_BT_ADV_MAX]) {
    uint32_t n = 0u;
    out[n++] = 2u; /* length: the type and one byte */
    out[n++] = AD_FLAGS;
    out[n++] = FLAGS_LE_GENERAL;
    out[n++] = 1u + TPP_BT_UUID_BYTES;
    out[n++] = AD_UUID128_COMPLETE;
    memcpy(out + n, tpp_bt_uuid_service, TPP_BT_UUID_BYTES);
    return n + TPP_BT_UUID_BYTES;
}

uint32_t tpp_bt_scan_response(const char *name, uint32_t len,
                              uint8_t out[TPP_BT_ADV_MAX]) {
    if (name == NULL || len == 0u || len > TPP_BT_NAME_MAX) {
        return 0u;
    }
    out[0] = (uint8_t)(len + 1u); /* the type and the name */
    out[1] = AD_NAME_COMPLETE;
    memcpy(out + 2, name, len);
    return len + 2u;
}

uint16_t tpp_bt_preferred_mtu(uint32_t max_unit) {
    const uint32_t mtu =
        max_unit > MTU_LARGEST - ATT_HEADER ? MTU_LARGEST : max_unit + ATT_HEADER;
    return (uint16_t)(mtu < MTU_DEFAULT ? MTU_DEFAULT : mtu);
}

uint32_t tpp_bt_unit(uint32_t att_mtu, uint32_t max_unit) {
    const uint32_t unit = att_mtu > ATT_HEADER ? att_mtu - ATT_HEADER : 0u;
    const uint32_t capped = unit > max_unit ? max_unit : unit;
    return capped < UNIT_MIN ? UNIT_MIN : capped;
}

uint32_t tpp_bt_notifications_on(const uint8_t *value, uint32_t size) {
    if (value == NULL || size == 0u) {
        return 0u;
    }
    const uint32_t v =
        size == 1u ? value[0] : (uint32_t)value[0] | ((uint32_t)value[1] << 8);
    return (v & 1u) != 0u ? 1u : 0u;
}

uint16_t tpp_bt_write_split(uint32_t pktlen, uint32_t cap, uint32_t *copy) {
    *copy = pktlen < cap ? pktlen : cap;
    return (uint16_t)(pktlen > 0xFFFFu ? 0xFFFFu : pktlen);
}

int32_t tpp_bt_notified(int32_t rc, const int32_t *busy, uint32_t count) {
    if (rc == 0) {
        return TPP_LINK_OK;
    }
    for (uint32_t i = 0u; busy != NULL && i < count; i++) {
        if (busy[i] == rc) {
            return TPP_LINK_E_WOULD_BLOCK;
        }
    }
    return TPP_LINK_E_IO;
}
