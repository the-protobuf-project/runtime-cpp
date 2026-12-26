/**
 * @file layout.h
 * The parts of the NimBLE port that need no NimBLE (api.md section 7.1), so that a computer can test them: the bytes of the advertising data and of the
 * scan response, the UUIDs in the byte order of the air, the arithmetic of the ATT MTU and the unit size, and the meaning of the codes that NimBLE's calls return.
 * Plain functions of their arguments: no state, no allocation, no call into the stack.
 */
#ifndef TPP_LINK_PLATFORMS_STACKS_BLUETOOTH_NIMBLE_LAYOUT_H_
#define TPP_LINK_PLATFORMS_STACKS_BLUETOOTH_NIMBLE_LAYOUT_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** The bytes of a 128-bit UUID. */
#define TPP_NIMBLE_UUID_BYTES 16u
/** The most bytes of legacy advertising data, and of a legacy scan response (Core Specification 5.4, Vol 6, Part B, 2.3.1.3 and 2.3.2.2). */
#define TPP_NIMBLE_ADV_MAX 31u
/** The most bytes of the name in the scan response: 31 less the length byte and the type byte of its AD structure. */
#define TPP_NIMBLE_NAME_MAX 29u

/** The service UUID E4112112-D52A-4AB3-9147-E635778DED59 as 16 bytes, least significant first: the order of the air and of NimBLE's BLE_UUID128_INIT. */
#define TPP_NIMBLE_UUID_SERVICE_LE 0x59, 0xed, 0x8d, 0x77, 0x35, 0xe6, 0x47, 0x91, 0xb3, 0x4a, 0x2a, 0xd5, 0x12, 0x21, 0x11, 0xe4
/** The UUID F3925508-CCE0-4D66-94C5-053AB5B0AA8B of "to device", least significant byte first. */
#define TPP_NIMBLE_UUID_TO_DEVICE_LE 0x8b, 0xaa, 0xb0, 0xb5, 0x3a, 0x05, 0xc5, 0x94, 0x66, 0x4d, 0xe0, 0xcc, 0x08, 0x55, 0x92, 0xf3
/** The UUID 491670C2-B484-46EC-A10E-B152F4391578 of "from device", least significant byte first. */
#define TPP_NIMBLE_UUID_FROM_DEVICE_LE 0x78, 0x15, 0x39, 0xf4, 0x52, 0xb1, 0x0e, 0xa1, 0xec, 0x46, 0x84, 0xb4, 0xc2, 0x70, 0x16, 0x49

/** The service UUID, least significant byte first (the contents of TPP_NIMBLE_UUID_SERVICE_LE). */
extern const uint8_t tpp_nimble_uuid_service[TPP_NIMBLE_UUID_BYTES];
/** The UUID of "to device", least significant byte first. */
extern const uint8_t tpp_nimble_uuid_to_device[TPP_NIMBLE_UUID_BYTES];
/** The UUID of "from device", least significant byte first. */
extern const uint8_t tpp_nimble_uuid_from_device[TPP_NIMBLE_UUID_BYTES];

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
 * Writes the advertising data into out: the Flags structure (LE General Discoverable Mode, BR/EDR not supported: 0x06) and the Complete List of 128-bit
 * Service Class UUIDs with the service of Link, 21 bytes. Returns the number of bytes written.
 */
uint32_t tpp_nimble_adv_data(uint8_t out[TPP_NIMBLE_ADV_MAX]);

/**
 * Writes the scan response into out: the Complete Local Name structure for the len bytes of name. Returns the bytes written (len + 2), or 0 and
 * nothing written when name is NULL or len is 0 or above TPP_NIMBLE_NAME_MAX.
 */
uint32_t tpp_nimble_scan_response(const char *name, uint32_t len, uint8_t out[TPP_NIMBLE_ADV_MAX]);

/** The ATT MTU to offer for a largest unit: max_unit + 3 (the header of a notification), at least 23 (the default MTU) and at most 517 (514 + 3). */
uint16_t tpp_nimble_preferred_mtu(uint32_t max_unit);

/** The unit size for an ATT MTU: att_mtu - 3, at most max_unit, at least 20 (spec.md section 4.6). */
uint32_t tpp_nimble_unit(uint32_t att_mtu, uint32_t max_unit);

/**
 * The value of a NOTIFIED record for the code that ble_gatts_notify_custom returned: 0 for 0; TPP_LINK_E_WOULD_BLOCK for a code that means "no buffer now"
 * (EAGAIN, ENOMEM, EBUSY, ENOMEM_EVT, ESTALLED); else TPP_LINK_E_IO.
 */
int32_t tpp_nimble_notified(int rc);

/** What ble_gap_terminate's code means for tpp_bt_port_disconnect: OK for 0 and EALREADY (it ends already), BAD_STATE for ENOTCONN, else IO. */
int32_t tpp_nimble_terminated(int rc);

/**
 * Splits a write of pktlen bytes for a record that keeps cap bytes at most: returns the len of the record (the true length, at most 65535, never cut) and sets
 * *copy to the bytes to copy (at most cap). A write longer than cap is posted with its true len, and the binding ends such a connection.
 */
uint16_t tpp_nimble_write_split(uint32_t pktlen, uint32_t cap, uint32_t *copy);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_PLATFORMS_STACKS_BLUETOOTH_NIMBLE_LAYOUT_H_ */
