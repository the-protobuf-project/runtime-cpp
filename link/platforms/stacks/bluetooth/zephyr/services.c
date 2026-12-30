// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/stacks/bluetooth/zephyr/services.c The attribute table of Link's
 * service (spec.md section 4.6) for Zephyr's host, and its methods: the writes of the
 * central and the subscription (the CCC). @ingroup link_stacks */
#include <errno.h>

#include "link/platforms/stacks/bluetooth/zephyr/state.h"

/*
 * The UUIDs are port.h's (E4112112-D52A-4AB3-9147-E635778DED59,
 * F3925508-CCE0-4D66-94C5-053AB5B0AA8B, 491670C2-B484-46EC-A10E-B152F4391578), as
 * BT_UUID_128_ENCODE writes them (least significant byte first). The table is one array
 * in RAM, registered at run time (CONFIG_BT_GATT_DYNAMIC_DB): "encrypted" is a choice of
 * the program, so the permissions of the attributes are set when the service is added,
 * not when it is built. The properties are the ones of spec.md 4.6: "to device" Write
 * Without Response, "from device" Notify. With encryption: a write to "to device" needs
 * an encrypted link, so does the write of the CCC (the subscription), and "from device"
 * gets READ_ENCRYPT, which is the permission that bt_gatt_notify_cb checks before it
 * sends.
 */
/// The UUID of Link's service.
#define SERVICE_UUID     \
    BT_UUID_DECLARE_128( \
        BT_UUID_128_ENCODE(0xe4112112, 0xd52a, 0x4ab3, 0x9147, 0xe635778ded59))
/// The UUID of "to device".
#define TO_DEVICE_UUID   \
    BT_UUID_DECLARE_128( \
        BT_UUID_128_ENCODE(0xf3925508, 0xcce0, 0x4d66, 0x94c5, 0x053ab5b0aa8b))
/// The UUID of "from device".
#define FROM_DEVICE_UUID \
    BT_UUID_DECLARE_128( \
        BT_UUID_128_ENCODE(0x491670c2, 0xb484, 0x46ec, 0xa10e, 0xb152f4391578))

/** The places in the table (the macros below make two attributes of a characteristic: its
 * declaration, then its value). */
enum {
    TO_VALUE = 2,   /**< the value of "to device" */
    FROM_VALUE = 4, /**< the value of "from device" */
    CCC = 5         /**< the Client Characteristic Configuration of "from device" */
};

static ssize_t write_to_device(struct bt_conn *conn, const struct bt_gatt_attr *attr,
                               const void *buf, uint16_t len, uint16_t offset,
                               uint8_t flags);
static void subscription_changed(const struct bt_gatt_attr *attr, uint16_t value);

/** The attribute table of the service; the permissions are set by tpp_zbt_add_service. */
static struct bt_gatt_attr g_attrs[] = {
    BT_GATT_PRIMARY_SERVICE(SERVICE_UUID),
    BT_GATT_CHARACTERISTIC(TO_DEVICE_UUID, BT_GATT_CHRC_WRITE_WITHOUT_RESP,
                           BT_GATT_PERM_WRITE, NULL, write_to_device, NULL),
    BT_GATT_CHARACTERISTIC(FROM_DEVICE_UUID, BT_GATT_CHRC_NOTIFY, BT_GATT_PERM_NONE, NULL,
                           NULL, NULL),
    BT_GATT_CCC(subscription_changed, BT_GATT_PERM_READ | BT_GATT_PERM_WRITE),
};
/// the service of g_attrs, as the host registers it
static struct bt_gatt_service g_service = BT_GATT_SERVICE(g_attrs);
/// the service is in the host's table
static int g_added;

const struct bt_gatt_attr *tpp_zbt_from_attr(void) {
    return &g_attrs[FROM_VALUE];
}

int tpp_zbt_add_service(uint32_t encrypted) {
    if (g_added) {
        return 0;
    }
    /* The table is a static array: the permissions are written before it is given to the
     * host, which keeps its own bookkeeping elsewhere. */
    g_attrs[TO_VALUE].perm =
        encrypted != 0u ? BT_GATT_PERM_WRITE_ENCRYPT : BT_GATT_PERM_WRITE;
    g_attrs[FROM_VALUE].perm =
        encrypted != 0u ? BT_GATT_PERM_READ_ENCRYPT : BT_GATT_PERM_NONE;
    g_attrs[CCC].perm = encrypted != 0u ? (BT_GATT_PERM_READ | BT_GATT_PERM_WRITE_ENCRYPT)
                                        : (BT_GATT_PERM_READ | BT_GATT_PERM_WRITE);
    const int rc = bt_gatt_service_register(&g_service);
    g_added = rc == 0;
    return rc;
}

void tpp_zbt_remove_service(void) {
    if (g_added) {
        (void)bt_gatt_service_unregister(&g_service);
        g_added = 0;
    }
}

/** ATT write command (or request) to "to device": one write is one record with the bytes
 * as received, at most what the record keeps (post cuts), the true length always (the
 * binding ends a connection with a longer one). The host's RX thread. @param conn the
 * connection that wrote @param attr unused @param buf the bytes written
 * @param len their length @param offset the offset of the write @param flags the host's
 * BT_GATT_WRITE_FLAG_* @return len, or a BT_GATT_ERR that refuses the write */
static ssize_t write_to_device(struct bt_conn *conn, const struct bt_gatt_attr *attr,
                               const void *buf, uint16_t len, uint16_t offset,
                               uint8_t flags) {
    (void)attr;
    tpp_zbt_state *s = tpp_zbt_current();
    struct bt_conn *mine = s == NULL ? NULL : tpp_zbt_conn_ref(s);
    const int ours = mine != NULL && mine == conn;
    if (mine != NULL) {
        bt_conn_unref(mine);
    }
    if (!ours) {
        return BT_GATT_ERR(BT_ATT_ERR_UNLIKELY);
    }
    if (offset != 0u || (flags & BT_GATT_WRITE_FLAG_PREPARE) != 0u) {
        return BT_GATT_ERR(BT_ATT_ERR_INVALID_OFFSET);
    }
    (void)tpp_zbt_post(s, TPP_BT_WRITE, s->gen, 0, (const uint8_t *)buf, len);
    return (ssize_t)len;
}

/** The CCC of "from device" changed (the host's thread that handled the write): posts the
 * subscription of our connection, as the host keeps it. @param attr unused
 * @param value unused: the aggregate over connections */
static void subscription_changed(const struct bt_gatt_attr *attr, uint16_t value) {
    (void)attr;
    (void)value; /* the aggregate over connections: the port asks about its own (see
                    port.c, 2) */
    tpp_zbt_state *s = tpp_zbt_current();
    struct bt_conn *conn = s == NULL ? NULL : tpp_zbt_conn_ref(s);
    if (conn == NULL) {
        return;
    }
    const int on =
        bt_gatt_is_subscribed(conn, &g_attrs[FROM_VALUE], BT_GATT_CCC_NOTIFY) ? 1 : 0;
    bt_conn_unref(conn);
    tpp_zbt_flags(s, on != 0 ? TPP_ZBT_F_SUB : 0u, on != 0 ? 0u : TPP_ZBT_F_SUB);
    (void)tpp_zbt_post(s, TPP_BT_SUBSCRIBED, s->gen, on, NULL, 0u);
}
