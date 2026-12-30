// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/bluetooth/layout.h
 * The parts of a Bluetooth port that need no Bluetooth stack (api.md section 7.1),
 * written once for NimBLE, BTstack and Zephyr, so that a computer can test them: the
 * bytes of the advertising data and of the scan response with the 128-bit service UUID,
 * the UUIDs in both byte orders, the arithmetic of the ATT MTU and the unit size, the
 * decoding of a Client Characteristic Configuration write, the cut of a write to what a
 * record keeps, and the mapping of a stack's result of a notification to the value of a
 * TPP_BT_NOTIFIED record. Plain functions of their arguments: no state, no allocation, no
 * call into a stack. What a stack alone decides (which of its codes mean "no buffer now")
 * is a table that its port gives to tpp_bt_notified.
 * @ingroup link_bluetooth */
#ifndef TPP_LINK_DRIVERS_BLUETOOTH_LAYOUT_H_
#define TPP_LINK_DRIVERS_BLUETOOTH_LAYOUT_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** The bytes of a 128-bit UUID. */
#define TPP_BT_UUID_BYTES 16u
/** The most bytes of legacy advertising data, and of a legacy scan response (Core
 * Specification 5.4, Vol 6, Part B, 2.3.1.3 and 2.3.2.2). */
#define TPP_BT_ADV_MAX 31u
/** The most bytes of the name in the scan response: 31 less the length byte and the type
 * byte of its AD structure. */
#define TPP_BT_NAME_MAX 29u

/** The service UUID E4112112-D52A-4AB3-9147-E635778DED59 as 16 bytes, least significant
 * first: the order of the air and of NimBLE's BLE_UUID128_INIT. */
#define TPP_BT_UUID_SERVICE_LE                                                          \
    0x59, 0xed, 0x8d, 0x77, 0x35, 0xe6, 0x47, 0x91, 0xb3, 0x4a, 0x2a, 0xd5, 0x12, 0x21, \
        0x11, 0xe4
/** The UUID F3925508-CCE0-4D66-94C5-053AB5B0AA8B of "to device", least significant byte
 * first. */
#define TPP_BT_UUID_TO_DEVICE_LE                                                        \
    0x8b, 0xaa, 0xb0, 0xb5, 0x3a, 0x05, 0xc5, 0x94, 0x66, 0x4d, 0xe0, 0xcc, 0x08, 0x55, \
        0x92, 0xf3
/** The UUID 491670C2-B484-46EC-A10E-B152F4391578 of "from device", least significant byte
 * first. */
#define TPP_BT_UUID_FROM_DEVICE_LE                                                      \
    0x78, 0x15, 0x39, 0xf4, 0x52, 0xb1, 0x0e, 0xa1, 0xec, 0x46, 0x84, 0xb4, 0xc2, 0x70, \
        0x16, 0x49

/** The service UUID, least significant byte first (the contents of
 * TPP_BT_UUID_SERVICE_LE). */
extern const uint8_t tpp_bt_uuid_service[TPP_BT_UUID_BYTES];
/** The UUID of "to device", least significant byte first. */
extern const uint8_t tpp_bt_uuid_to_device[TPP_BT_UUID_BYTES];
/** The UUID of "from device", least significant byte first. */
extern const uint8_t tpp_bt_uuid_from_device[TPP_BT_UUID_BYTES];
/** The service UUID, most significant byte first, as the text reads: the order that
 * BTstack's gatt_server_get_*_with_uuid128 take. */
extern const uint8_t tpp_bt_uuid_service_be[TPP_BT_UUID_BYTES];
/** The UUID of "to device", most significant byte first. */
extern const uint8_t tpp_bt_uuid_to_device_be[TPP_BT_UUID_BYTES];
/** The UUID of "from device", most significant byte first. */
extern const uint8_t tpp_bt_uuid_from_device_be[TPP_BT_UUID_BYTES];

/**
 * Writes the advertising data into out: the Flags structure (LE General Discoverable
 Mode, BR/EDR not supported: 0x06) and the Complete List of 128-bit
 * Service Class UUIDs with the service of Link, 21 bytes. Returns the number of bytes
 written.
 @param out receives the advertising data @return the bytes written */
uint32_t tpp_bt_adv_data(uint8_t out[TPP_BT_ADV_MAX]);

/**
 * Writes the scan response into out: the Complete Local Name structure for the len bytes
 of name. Returns the bytes written (len + 2), or 0 and
 * nothing written when name is NULL or len is 0 or above TPP_BT_NAME_MAX.
 @param name the local name @param len its length @param out receives the scan response
 @return the bytes written (len + 2), or 0 and nothing written when name is NULL or len is
 0 or above TPP_BT_NAME_MAX */
uint32_t tpp_bt_scan_response(const char *name, uint32_t len,
                              uint8_t out[TPP_BT_ADV_MAX]);

/** The ATT MTU to offer for a largest unit: max_unit + 3 (the header of a notification),
 * at least 23 (the default MTU) and at most 517 (514 + 3). @param max_unit the largest
 * unit @return the ATT MTU to offer for a largest unit */
uint16_t tpp_bt_preferred_mtu(uint32_t max_unit);

/** The unit size for an ATT MTU: att_mtu - 3, at most max_unit, at least 20 (spec.md
 * section 4.6). @param att_mtu the ATT MTU of the connection @param max_unit the largest
 * unit @return the unit size for an ATT MTU */
uint32_t tpp_bt_unit(uint32_t att_mtu, uint32_t max_unit);

/**
 * Whether a write of size bytes to a Client Characteristic Configuration enables
 notifications: 0 for a size of 0, the first byte for one byte, the
 * little-endian value of the first two bytes for more; bit 0 is "notifications". Returns
 1 or 0 (indications, bit 1, are not used by Link).
 @param value the bytes written @param size their count @return non-zero when the write
 enables notifications */
uint32_t tpp_bt_notifications_on(const uint8_t *value, uint32_t size);

/**
 * Splits a write of pktlen bytes for a record that keeps cap bytes at most: returns the
 len of the record (the true length, at most 65535, never cut) and sets
 * *copy to the bytes to copy (at most cap). A write longer than cap is posted with its
 true len, and the binding ends such a connection.
 @param pktlen the length of the write @param cap the most bytes the record keeps
 @param copy receives the bytes to copy @return the length to record */
uint16_t tpp_bt_write_split(uint32_t pktlen, uint32_t cap, uint32_t *copy);

/**
 * The value of a TPP_BT_NOTIFIED record for the result rc of a stack's call that starts a
 notification: 0 for 0; TPP_LINK_E_WOULD_BLOCK when rc is one
 * of the count codes of busy (the stack's codes for "no buffer now"); else TPP_LINK_E_IO.
 busy may be NULL when count is 0.
 @param rc the result of the stack's call @param busy the stack's codes that mean busy
 @param count their number @return the value of a TPP_BT_NOTIFIED record for the result rc
 of a stack's call that starts a notification */
int32_t tpp_bt_notified(int32_t rc, const int32_t *busy, uint32_t count);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_DRIVERS_BLUETOOTH_LAYOUT_H_ */
