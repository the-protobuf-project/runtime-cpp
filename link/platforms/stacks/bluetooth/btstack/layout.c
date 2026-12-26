/* The pure parts of the BTstack port; see layout.h. Bytes follow the Bluetooth Core Specification 5.4, Vol 3, Part C, section 11 (Advertising and Scan Response Data format). */
#include "link/platforms/stacks/bluetooth/btstack/layout.h"

#include <stddef.h>
#include <string.h>

#include "tpp/link/codes.h"

#define AD_FLAGS 0x01u              /* the AD type "Flags" */
#define AD_UUID128_COMPLETE 0x07u   /* the AD type "Complete List of 128-bit Service Class UUIDs" */
#define AD_NAME_COMPLETE 0x09u      /* the AD type "Complete Local Name" */
#define FLAGS_LE_GENERAL 0x06u      /* LE General Discoverable Mode (bit 1) and BR/EDR Not Supported (bit 2) */
#define ATT_HEADER 3u               /* the opcode and the handle of a notification, or of a write command */
#define MTU_DEFAULT 23u
#define MTU_LARGEST 517u            /* 514 + 3: the largest unit of port.h */
#define UNIT_MIN 20u

const uint8_t tpp_btstack_uuid_service[TPP_BTSTACK_UUID_BYTES] = {TPP_BTSTACK_UUID_SERVICE_BE};
const uint8_t tpp_btstack_uuid_to_device[TPP_BTSTACK_UUID_BYTES] = {TPP_BTSTACK_UUID_TO_DEVICE_BE};
const uint8_t tpp_btstack_uuid_from_device[TPP_BTSTACK_UUID_BYTES] = {TPP_BTSTACK_UUID_FROM_DEVICE_BE};

uint32_t tpp_btstack_adv_data(uint8_t out[TPP_BTSTACK_ADV_MAX]) {
    uint32_t n = 0u;
    out[n++] = 2u;                      /* length: the type and one byte */
    out[n++] = AD_FLAGS;
    out[n++] = FLAGS_LE_GENERAL;
    out[n++] = 1u + TPP_BTSTACK_UUID_BYTES;
    out[n++] = AD_UUID128_COMPLETE;
    for (uint32_t i = 0u; i < TPP_BTSTACK_UUID_BYTES; i++) {   /* on the air the least significant byte comes first */
        out[n + i] = tpp_btstack_uuid_service[TPP_BTSTACK_UUID_BYTES - 1u - i];
    }
    return n + TPP_BTSTACK_UUID_BYTES;
}

uint32_t tpp_btstack_scan_response(const char *name, uint32_t len, uint8_t out[TPP_BTSTACK_ADV_MAX]) {
    if (name == NULL || len == 0u || len > TPP_BTSTACK_NAME_MAX) {
        return 0u;
    }
    out[0] = (uint8_t)(len + 1u);       /* the type and the name */
    out[1] = AD_NAME_COMPLETE;
    memcpy(out + 2, name, len);
    return len + 2u;
}

uint16_t tpp_btstack_preferred_mtu(uint32_t max_unit) {
    const uint32_t mtu = max_unit > MTU_LARGEST - ATT_HEADER ? MTU_LARGEST : max_unit + ATT_HEADER;
    return (uint16_t)(mtu < MTU_DEFAULT ? MTU_DEFAULT : mtu);
}

uint32_t tpp_btstack_unit(uint32_t att_mtu, uint32_t max_unit) {
    const uint32_t unit = att_mtu > ATT_HEADER ? att_mtu - ATT_HEADER : 0u;
    const uint32_t capped = unit > max_unit ? max_unit : unit;
    return capped < UNIT_MIN ? UNIT_MIN : capped;
}

uint32_t tpp_btstack_notifications_on(const uint8_t *value, uint32_t size) {
    if (value == NULL || size == 0u) {
        return 0u;
    }
    const uint32_t v = size == 1u ? value[0] : (uint32_t)value[0] | ((uint32_t)value[1] << 8);
    return (v & 1u) != 0u ? 1u : 0u;
}

int32_t tpp_btstack_notified(uint32_t status) {
    switch (status) {
    case 0u:
        return TPP_LINK_OK;
    case TPP_BTSTACK_S_BUSY:
    case TPP_BTSTACK_S_ALLOC_FAILED:
    case TPP_BTSTACK_S_ACL_BUFFERS_FULL:
    case TPP_BTSTACK_S_CONTROLLER_BUSY:
    case TPP_BTSTACK_S_MEMORY_CAPACITY:
        return TPP_LINK_E_WOULD_BLOCK;
    default:
        return TPP_LINK_E_IO;
    }
}

int32_t tpp_btstack_requested(uint32_t status) {
    if (status == 0u) {
        return TPP_LINK_OK;
    }
    return (status == TPP_BTSTACK_S_UNKNOWN_CONNECTION || status == TPP_BTSTACK_S_COMMAND_DISALLOWED) ? TPP_LINK_E_BAD_STATE : TPP_LINK_E_IO;
}
