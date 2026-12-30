// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file firmware/hw/esp-idf/store_room.h
 * How much room of NVS the application's values leave for the library's own (store.c).
 * Numbers only, no framework header, so a test on a computer checks them.
 *
 * What ESP-IDF 6.1.0 says (read in nvs_flash/src on a computer, not seen on a board): a
 * page has 126 entries of 32 bytes. A blob takes one entry for its index, one for the
 * head of each piece, and its bytes; it may be cut in two pieces at the end of a page. A
 * change writes the new value before the old one goes. One page is always kept free
 * (available_entries of nvs_get_stats leaves it out), and when a page is needed, the one
 * with the most unused entries is copied into it.
 *
 * So free entries help only when enough of them come together in one page. The rule keeps
 * 24 for each page of the partition: then at least one page has 24 or more unused, and a
 * full record (11) finds place with its copy. That is true for what goes through this
 * file. THE PARTITION IS SHARED: Wi-Fi, Bluetooth and an application that calls NVS
 * itself are not asked, and they can still fill it. So the room is likely and not
 * guaranteed. Only a partition that nobody else writes would guarantee it.
 * @ingroup fw_hw */
#ifndef TPP_HW_ESP_IDF_STORE_ROOM_H_
#define TPP_HW_ESP_IDF_STORE_ROOM_H_

#include <stdint.h>

/** The entries of one page. */
#define TPP_IDF_NVS_PAGE 126u
/** The entries that an application leaves for each page of the partition. */
#define TPP_IDF_NVS_KEEP 24u

/** The most entries that a value of len bytes takes; 0 for no value. @param len the size
 * of the value @return the entries */
static inline uint32_t tpp_idf_store_entries(uint32_t len) {
    return len == 0u ? 0u : 3u + (len + 31u) / 32u;
}

/**
 * 1 when an application may write len bytes over a value of old_len bytes (0: there is
 * none), with available of total entries left. A value that does not grow is let through:
 * a store that an older firmware filled keeps working. @param available the entries left
 * @param total all entries
 * @param len the size of the new value @param old_len the size of the old one @return 1,
 * or 0
 */
static inline int tpp_idf_store_room(uint32_t available, uint32_t total, uint32_t len,
                                     uint32_t old_len) {
    const uint32_t need = tpp_idf_store_entries(len);
    return need <= tpp_idf_store_entries(old_len) ||
           available >= need + (total / TPP_IDF_NVS_PAGE) * TPP_IDF_NVS_KEEP;
}

#endif /* TPP_HW_ESP_IDF_STORE_ROOM_H_ */
