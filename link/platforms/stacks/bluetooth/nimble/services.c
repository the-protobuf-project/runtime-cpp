// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/bluetooth/nimble/services.c The attribute table of Link's
 * service (spec.md section 4.6) for NimBLE, and its access callback: the writes of the
 * central. @ingroup link_stacks */
#include "link/platforms/stacks/bluetooth/nimble/state.h"

/*
 * The flags are NimBLE's, host/ble_gatt.h: BLE_GATT_CHR_F_WRITE_NO_RSP (Write Without
 * Response) and BLE_GATT_CHR_F_NOTIFY (Notify) are the properties of spec.md section 4.6.
 * With encryption BLE_GATT_CHR_F_WRITE_ENC (a write needs an encrypted link: ATT's
 * BLE_ATT_F_WRITE_ENC) and BLE_GATT_CHR_F_NOTIFY_INDICATE_ENC are added; the second is
 * what ble_gatts.c turns into BLE_ATT_F_WRITE_ENC on the CCCD that it creates for the
 * Notify characteristic, so that a subscription needs an encrypted link. (The CCCD stays
 * readable on a link that is not encrypted: NimBLE has no flag for that, and a read
 * subscribes to nothing.)
 */
#define NO_RSP BLE_GATT_CHR_F_WRITE_NO_RSP  ///< Write Without Response
#define NOTIFY BLE_GATT_CHR_F_NOTIFY        ///< Notify
#define WRITE_ENC BLE_GATT_CHR_F_WRITE_ENC  ///< a write needs an encrypted link
#define NOTIFY_ENC \
    BLE_GATT_CHR_F_NOTIFY_INDICATE_ENC  ///< a subscription needs an encrypted link (on
                                        ///< the CCCD)

/// the UUID of Link's service
static const ble_uuid128_t kService = BLE_UUID128_INIT(TPP_BT_UUID_SERVICE_LE);
/// the UUID of "to device"
static const ble_uuid128_t kToDevice = BLE_UUID128_INIT(TPP_BT_UUID_TO_DEVICE_LE);
/// the UUID of "from device"
static const ble_uuid128_t kFromDevice = BLE_UUID128_INIT(TPP_BT_UUID_FROM_DEVICE_LE);

static int access_cb(uint16_t conn_handle, uint16_t attr_handle,
                     struct ble_gatt_access_ctxt *ctxt, void *arg);

/** The characteristics without encryption. The two tables differ in their flags only;
 * NimBLE keeps the pointers, so they are const and live as long as the program. */
static const struct ble_gatt_chr_def kCharsOpen[] = {
    {.uuid = &kToDevice.u, .access_cb = access_cb, .flags = NO_RSP},
    {.uuid = &kFromDevice.u, .access_cb = access_cb, .flags = NOTIFY},
    {0},
};
/** The characteristics that need an encrypted link. */
static const struct ble_gatt_chr_def kCharsEnc[] = {
    {.uuid = &kToDevice.u, .access_cb = access_cb, .flags = NO_RSP | WRITE_ENC},
    {.uuid = &kFromDevice.u, .access_cb = access_cb, .flags = NOTIFY | NOTIFY_ENC},
    {0},
};
/** The service with kCharsOpen. */
static const struct ble_gatt_svc_def kServicesOpen[] = {
    {.type = BLE_GATT_SVC_TYPE_PRIMARY,
     .uuid = &kService.u,
     .characteristics = kCharsOpen},
    {0},
};
/** The service with kCharsEnc. */
static const struct ble_gatt_svc_def kServicesEnc[] = {
    {.type = BLE_GATT_SVC_TYPE_PRIMARY,
     .uuid = &kService.u,
     .characteristics = kCharsEnc},
    {0},
};

/* The numbers that layout.c knows are the ones of host/ble_hs.h. */
_Static_assert(TPP_NIMBLE_E_EAGAIN == BLE_HS_EAGAIN &&
                   TPP_NIMBLE_E_EALREADY == BLE_HS_EALREADY &&
                   TPP_NIMBLE_E_ENOMEM == BLE_HS_ENOMEM &&
                   TPP_NIMBLE_E_ENOTCONN == BLE_HS_ENOTCONN &&
                   TPP_NIMBLE_E_EBUSY == BLE_HS_EBUSY &&
                   TPP_NIMBLE_E_ENOMEM_EVT == BLE_HS_ENOMEM_EVT &&
                   TPP_NIMBLE_E_ESTALLED == BLE_HS_ESTALLED,
               "the codes of layout.h are NimBLE's");

int tpp_nimble_add_services(uint32_t encrypted) {
    const struct ble_gatt_svc_def *defs = encrypted != 0u ? kServicesEnc : kServicesOpen;
    const int rc = ble_gatts_count_cfg(defs);
    return rc != 0 ? rc : ble_gatts_add_svcs(defs);
}

int tpp_nimble_find_handle(tpp_nimble_state *s) {
    uint16_t handle = 0u;
    const int rc = ble_gatts_find_chr(&kService.u, &kFromDevice.u, NULL, &handle);
    if (rc == 0) {
        s->from = handle;
    }
    return rc;
}

/** The access callback of both characteristics: posts a write of "to device" as a WRITE
 * record. Host task. One write without response = one record: the bytes as received, at
 * most the record keeps, with the true length (never cut: the binding ends a connection
 * with a longer one).
 * @param conn_handle the connection @param attr_handle the attribute accessed @param ctxt
 * the access, with the bytes written @param arg unused
 * @return 0, or BLE_ATT_ERR_UNLIKELY for an access that is not a write of our connection
 */
static int access_cb(uint16_t conn_handle, uint16_t attr_handle,
                     struct ble_gatt_access_ctxt *ctxt, void *arg) {
    (void)arg;
    tpp_nimble_state *s = tpp_nimble_current();
    if (s == NULL || ctxt->op != BLE_GATT_ACCESS_OP_WRITE_CHR ||
        !tpp_nimble_has(s, TPP_NIMBLE_F_CONN) || conn_handle != s->conn ||
        attr_handle == s->from) {
        return BLE_ATT_ERR_UNLIKELY;
    }
    uint8_t buf[TPP_BT_PORT_MAX_UNIT];
    uint32_t copy = 0u;
    const uint32_t cap = sizeof buf;
    const uint16_t len = tpp_bt_write_split(OS_MBUF_PKTLEN(ctxt->om), cap, &copy);
    if (os_mbuf_copydata(ctxt->om, 0, (int)copy, buf) != 0) {
        return BLE_ATT_ERR_UNLIKELY;
    }
    (void)tpp_nimble_post(s, TPP_BT_WRITE, s->gen, 0, buf, len);
    return 0;
}
