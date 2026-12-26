/**
 * @file layout.h
 * The parts of the BTstack port that need no BTstack (api.md section 7.1), so that a computer can test them: the bytes of the advertising data and of the scan
 * response, the UUIDs in the byte order that BTstack's attribute lookups take, the arithmetic of the ATT MTU and the unit size, the decoding of a Client
 * Characteristic Configuration write, and the meaning of the status codes that BTstack's calls return. Plain functions of their arguments: no state, no allocation,
 * no call into the stack. (The NimBLE port has the same bytes in its own layout.c; the two could one day share a file.)
 */
#ifndef TPP_LINK_PLATFORMS_STACKS_BLUETOOTH_BTSTACK_LAYOUT_H_
#define TPP_LINK_PLATFORMS_STACKS_BLUETOOTH_BTSTACK_LAYOUT_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** The bytes of a 128-bit UUID. */
#define TPP_BTSTACK_UUID_BYTES 16u
/** The most bytes of legacy advertising data, and of a legacy scan response (Core Specification 5.4, Vol 6, Part B, 2.3.1.3 and 2.3.2.2). */
#define TPP_BTSTACK_ADV_MAX 31u
/** The most bytes of the name in the scan response: 31 less the length byte and the type byte of its AD structure. */
#define TPP_BTSTACK_NAME_MAX 29u

/** The service UUID E4112112-D52A-4AB3-9147-E635778DED59, most significant byte first: the order BTstack's gatt_server_get_*_with_uuid128 take. */
#define TPP_BTSTACK_UUID_SERVICE_BE 0xe4, 0x11, 0x21, 0x12, 0xd5, 0x2a, 0x4a, 0xb3, 0x91, 0x47, 0xe6, 0x35, 0x77, 0x8d, 0xed, 0x59
/** The UUID F3925508-CCE0-4D66-94C5-053AB5B0AA8B of "to device", most significant byte first. */
#define TPP_BTSTACK_UUID_TO_DEVICE_BE 0xf3, 0x92, 0x55, 0x08, 0xcc, 0xe0, 0x4d, 0x66, 0x94, 0xc5, 0x05, 0x3a, 0xb5, 0xb0, 0xaa, 0x8b
/** The UUID 491670C2-B484-46EC-A10E-B152F4391578 of "from device", most significant byte first. */
#define TPP_BTSTACK_UUID_FROM_DEVICE_BE 0x49, 0x16, 0x70, 0xc2, 0xb4, 0x84, 0x46, 0xec, 0xa1, 0x0e, 0xb1, 0x52, 0xf4, 0x39, 0x15, 0x78

/** The service UUID, most significant byte first (the contents of TPP_BTSTACK_UUID_SERVICE_BE). */
extern const uint8_t tpp_btstack_uuid_service[TPP_BTSTACK_UUID_BYTES];
/** The UUID of "to device", most significant byte first. */
extern const uint8_t tpp_btstack_uuid_to_device[TPP_BTSTACK_UUID_BYTES];
/** The UUID of "from device", most significant byte first. */
extern const uint8_t tpp_btstack_uuid_from_device[TPP_BTSTACK_UUID_BYTES];

/** The status codes of BTstack that tpp_btstack_notified and tpp_btstack_requested tell apart (bluetooth.h; the port static-asserts them). */
enum {
    TPP_BTSTACK_S_UNKNOWN_CONNECTION = 0x02,    /**< ERROR_CODE_UNKNOWN_CONNECTION_IDENTIFIER */
    TPP_BTSTACK_S_MEMORY_CAPACITY = 0x07,       /**< ERROR_CODE_MEMORY_CAPACITY_EXCEEDED */
    TPP_BTSTACK_S_COMMAND_DISALLOWED = 0x0c,    /**< ERROR_CODE_COMMAND_DISALLOWED */
    TPP_BTSTACK_S_CONTROLLER_BUSY = 0x3a,       /**< ERROR_CODE_CONTROLLER_BUSY */
    TPP_BTSTACK_S_BUSY = 0x55,                  /**< BTSTACK_BUSY */
    TPP_BTSTACK_S_ALLOC_FAILED = 0x56,          /**< BTSTACK_MEMORY_ALLOC_FAILED */
    TPP_BTSTACK_S_ACL_BUFFERS_FULL = 0x57       /**< BTSTACK_ACL_BUFFERS_FULL */
};

/**
 * Writes the advertising data into out: the Flags structure (LE General Discoverable Mode, BR/EDR not supported: 0x06) and the Complete List of 128-bit
 * Service Class UUIDs with the service of Link, 21 bytes. Returns the number of bytes written.
 */
uint32_t tpp_btstack_adv_data(uint8_t out[TPP_BTSTACK_ADV_MAX]);

/**
 * Writes the scan response into out: the Complete Local Name structure for the len bytes of name. Returns the bytes written (len + 2), or 0 and
 * nothing written when name is NULL or len is 0 or above TPP_BTSTACK_NAME_MAX.
 */
uint32_t tpp_btstack_scan_response(const char *name, uint32_t len, uint8_t out[TPP_BTSTACK_ADV_MAX]);

/** The ATT MTU to offer for a largest unit: max_unit + 3 (the header of a notification), at least 23 (the default MTU) and at most 517 (514 + 3). */
uint16_t tpp_btstack_preferred_mtu(uint32_t max_unit);

/** The unit size for an ATT MTU: att_mtu - 3, at most max_unit, at least 20 (spec.md section 4.6). */
uint32_t tpp_btstack_unit(uint32_t att_mtu, uint32_t max_unit);

/**
 * Whether a write of size bytes to a Client Characteristic Configuration enables notifications: 0 for a size of 0, the first byte for one byte, the
 * little-endian value of the first two bytes for more; bit 0 is "notifications". Returns 1 or 0 (indications, bit 1, are not used by Link).
 */
uint32_t tpp_btstack_notifications_on(const uint8_t *value, uint32_t size);

/**
 * The value of a NOTIFIED record for the status that att_server_notify returned: 0 for 0; TPP_LINK_E_WOULD_BLOCK for a status that means "no buffer now"
 * (BUSY, ALLOC_FAILED, ACL_BUFFERS_FULL, CONTROLLER_BUSY, MEMORY_CAPACITY); else TPP_LINK_E_IO.
 */
int32_t tpp_btstack_notified(uint32_t status);

/**
 * What the status of att_server_request_to_send_notification means for tpp_bt_port_notify: OK for 0, BAD_STATE for an unknown connection or a request that is
 * pending already (nothing follows), else IO.
 */
int32_t tpp_btstack_requested(uint32_t status);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_PLATFORMS_STACKS_BLUETOOTH_BTSTACK_LAYOUT_H_ */
