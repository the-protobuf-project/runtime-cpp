/* The pure parts of the NimBLE port; see layout.h. Bytes follow the Bluetooth Core Specification 5.4, Vol 3, Part C, section 11 (Advertising and Scan Response Data format). */
#include "link/platforms/stacks/bluetooth/nimble/layout.h"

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

const uint8_t tpp_nimble_uuid_service[TPP_NIMBLE_UUID_BYTES] = {TPP_NIMBLE_UUID_SERVICE_LE};
const uint8_t tpp_nimble_uuid_to_device[TPP_NIMBLE_UUID_BYTES] = {TPP_NIMBLE_UUID_TO_DEVICE_LE};
const uint8_t tpp_nimble_uuid_from_device[TPP_NIMBLE_UUID_BYTES] = {TPP_NIMBLE_UUID_FROM_DEVICE_LE};

uint32_t tpp_nimble_adv_data(uint8_t out[TPP_NIMBLE_ADV_MAX]) {
    uint32_t n = 0u;
    out[n++] = 2u;                      /* length: the type and one byte */
    out[n++] = AD_FLAGS;
    out[n++] = FLAGS_LE_GENERAL;
    out[n++] = 1u + TPP_NIMBLE_UUID_BYTES;
    out[n++] = AD_UUID128_COMPLETE;
    memcpy(out + n, tpp_nimble_uuid_service, TPP_NIMBLE_UUID_BYTES);
    return n + TPP_NIMBLE_UUID_BYTES;
}

uint32_t tpp_nimble_scan_response(const char *name, uint32_t len, uint8_t out[TPP_NIMBLE_ADV_MAX]) {
    if (name == NULL || len == 0u || len > TPP_NIMBLE_NAME_MAX) {
        return 0u;
    }
    out[0] = (uint8_t)(len + 1u);       /* the type and the name */
    out[1] = AD_NAME_COMPLETE;
    memcpy(out + 2, name, len);
    return len + 2u;
}

uint16_t tpp_nimble_preferred_mtu(uint32_t max_unit) {
    const uint32_t mtu = max_unit > MTU_LARGEST - ATT_HEADER ? MTU_LARGEST : max_unit + ATT_HEADER;
    return (uint16_t)(mtu < MTU_DEFAULT ? MTU_DEFAULT : mtu);
}

uint32_t tpp_nimble_unit(uint32_t att_mtu, uint32_t max_unit) {
    const uint32_t unit = att_mtu > ATT_HEADER ? att_mtu - ATT_HEADER : 0u;
    const uint32_t capped = unit > max_unit ? max_unit : unit;
    return capped < UNIT_MIN ? UNIT_MIN : capped;
}

int32_t tpp_nimble_notified(int rc) {
    switch (rc) {
    case 0:
        return TPP_LINK_OK;
    case TPP_NIMBLE_E_EAGAIN:
    case TPP_NIMBLE_E_ENOMEM:
    case TPP_NIMBLE_E_EBUSY:
    case TPP_NIMBLE_E_ENOMEM_EVT:
    case TPP_NIMBLE_E_ESTALLED:
        return TPP_LINK_E_WOULD_BLOCK;
    default:
        return TPP_LINK_E_IO;
    }
}

int32_t tpp_nimble_terminated(int rc) {
    if (rc == 0 || rc == TPP_NIMBLE_E_EALREADY) {
        return TPP_LINK_OK;
    }
    return rc == TPP_NIMBLE_E_ENOTCONN ? TPP_LINK_E_BAD_STATE : TPP_LINK_E_IO;
}

uint16_t tpp_nimble_write_split(uint32_t pktlen, uint32_t cap, uint32_t *copy) {
    *copy = pktlen < cap ? pktlen : cap;
    return (uint16_t)(pktlen > 0xFFFFu ? 0xFFFFu : pktlen);
}
