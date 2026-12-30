// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file updates/adaptors/zephyr/zephyr_map.h
 * Inside the Zephyr adaptor: the id of the flash area of a slot. The default is the
 * devicetree labels slot0_partition and slot1_partition, as MCUboot uses; a board whose
 * images have other labels sets TPP_UPDATES_ZEPHYR_SLOT0_ID and
 * TPP_UPDATES_ZEPHYR_SLOT1_ID.
 * @ingroup updates_adaptors */
#ifndef TPP_UPDATES_ZEPHYR_MAP_H_
#define TPP_UPDATES_ZEPHYR_MAP_H_

#include "tpp_updates_zephyr.h"

#ifndef TPP_UPDATES_ZEPHYR_SLOT0_ID
/** The flash area id of slot 0: the partition slot0_partition of the devicetree, unless
 * the build sets it. */
#define TPP_UPDATES_ZEPHYR_SLOT0_ID PARTITION_ID(slot0_partition)
#endif
#ifndef TPP_UPDATES_ZEPHYR_SLOT1_ID
/** The flash area id of slot 1: the partition slot1_partition of the devicetree, unless
 * the build sets it. */
#define TPP_UPDATES_ZEPHYR_SLOT1_ID PARTITION_ID(slot1_partition)
#endif

/** The flash area id of slot 0 or 1. @param slot 0 or 1 (any other is slot 1) @return the
 * id */
static inline uint8_t tpp_zephyr_area_id(uint8_t slot) {
    return slot == 0u ? (uint8_t)TPP_UPDATES_ZEPHYR_SLOT0_ID
                      : (uint8_t)TPP_UPDATES_ZEPHYR_SLOT1_ID;
}

#endif /* TPP_UPDATES_ZEPHYR_MAP_H_ */
