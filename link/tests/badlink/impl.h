// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/badlink/impl.h
 * Internal: the slot store and the fate engine of the bad link, shared by its source
 * files.
 * @ingroup link_tests */
#ifndef TPP_HOST_BADLINK_IMPL_H_
#define TPP_HOST_BADLINK_IMPL_H_

#include <stdint.h>

#include "link/tests/badlink/badlink.h"

#ifdef __cplusplus
extern "C" {
#endif

/** No slot. */
#define TPP_HOST_BAD_NONE UINT32_MAX

/** The bytes of slot idx (idx < slot_count). */
uint8_t *tpp_host_bad_slot_data(const tpp_host_bad *b, uint32_t idx);

/** Index of a free slot, or TPP_HOST_BAD_NONE. */
uint32_t tpp_host_bad_free_slot(const tpp_host_bad *b);

/** Index of the stored unit to deliver now (earliest due, then oldest), or
 * TPP_HOST_BAD_NONE. */
uint32_t tpp_host_bad_pick_due(const tpp_host_bad *b);

/** Free slot idx after its unit was delivered or dropped. */
void tpp_host_bad_free(tpp_host_bad *b, uint32_t idx);

/** Apply the fates to the unit of len bytes already copied into free slot idx: drop it,
 * or store it (and maybe a copy). */
void tpp_host_bad_ingest(tpp_host_bad *b, uint32_t idx, uint32_t len);

#ifdef __cplusplus
}
#endif

#endif /* TPP_HOST_BADLINK_IMPL_H_ */
