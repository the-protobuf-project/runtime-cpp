// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/boards/pico2w/examples/config/btstack_config.h
 * The BTstack configuration of the Bluetooth build test of the board pico2w: ENABLE_BLE
 * comes from the SDK; LE peripheral only, LE Secure Connections with the library's own
 * micro-ecc (in the SDK's copy), the data length extension, one connection, and an ACL
 * payload that holds the unit of Link: TPP_LINK_BT_MAX_UNIT (244) + 3 (ATT) + 4 (L2CAP) =
 * 251 at most, so 255. Written for this repository from BTstack's documentation of its
 * options; none of its lines are copied from BTstack. Licence: see port.c of the BTstack
 * port. COMPILES ONLY.
 * @ingroup link_boards */
#ifndef TPP_PICO2W_BTSTACK_CONFIG_H_
#define TPP_PICO2W_BTSTACK_CONFIG_H_

/** LE peripheral. */
#define ENABLE_LE_PERIPHERAL
/** LE Secure Connections (pairing for "encrypted"). */
#define ENABLE_LE_SECURE_CONNECTIONS
/** Its elliptic curve code is the library's micro-ecc. */
#define ENABLE_MICRO_ECC_FOR_LE_SECURE_CONNECTIONS
/** The data length extension: 251-byte link layer packets, so that one unit needs one
 * packet. */
#define ENABLE_LE_DATA_LENGTH_EXTENSION
/** The CYW43439 controller's HCI needs the packets sized to its transport. */
#define HCI_OUTGOING_PRE_BUFFER_SIZE 4
/** Alignment of the chunks of the HCI transport of the radio (a multiple of 4). */
#define HCI_ACL_CHUNK_SIZE_ALIGNMENT 4
/** The largest ACL payload: TPP_LINK_BT_MAX_UNIT + 7 rounded up. */
#define HCI_ACL_PAYLOAD_SIZE 255
/** The table that att_db_util builds at run time (the SDK's GATT services use it; Link's
 * own tables are compiled): bytes. */
#define MAX_ATT_DB_SIZE 512
/** The SDK compiles BTstack's stdout packet dump, which wants this (nothing is dumped
 * unless the application asks). */
#define ENABLE_PRINTF_HEXDUMP
/** One HCI connection. */
#define MAX_NR_HCI_CONNECTIONS 1
/** L2CAP: the ATT and SM channels are fixed ones, but the memory pools need a count. */
#define MAX_NR_L2CAP_SERVICES 1
/** L2CAP channels. */
#define MAX_NR_L2CAP_CHANNELS 1
/** Entries of the security manager's lookup queue. */
#define MAX_NR_SM_LOOKUP_ENTRIES 3
/** Entries of the whitelist. */
#define MAX_NR_WHITELIST_ENTRIES 1
/** Entries of the table of bonded devices. */
#define MAX_NR_LE_DEVICE_DB_ENTRIES 4
/** Bonds kept in flash (the TLV of the SDK's flash bank). */
#define NVM_NUM_DEVICE_DB_ENTRIES 4

#endif /* TPP_PICO2W_BTSTACK_CONFIG_H_ */
