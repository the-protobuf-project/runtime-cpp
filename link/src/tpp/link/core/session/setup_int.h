// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/core/session/setup_int.h
 * Internal to the session layer part two: what setup.c, setup_rx.c and setup_ctl.c share.
 * Nothing outside setup*.c includes it.
 * @ingroup link_session */
#ifndef TPP_LINK_CORE_SETUP_INT_H_
#define TPP_LINK_CORE_SETUP_INT_H_

#include <stdint.h>

#include "tpp/link.h"
#include "tpp/link/core/state.h"

#ifdef __cplusplus
extern "C" {
#endif

/** What my NAMES TLV says (spec.md section 8.5): *k = min(own n, peer n) with its digest
 * when I have one, else own n with its digest; k = 0 and digest 0 when that minimum is 0.
 * @param l the link @param k receives the count @param digest receives the digest */
void tpp_link_names_pick(const tpp_link *l, uint32_t *k, uint32_t *digest);

/** Becomes OPEN, with the OPEN event and the sessions_opened count, when my SETUP has
 * final ACK OK and the peer's SETUP was processed OK (spec.md section 8.6). @param l the
 * link */
void tpp_link_setup_check_open(tpp_link *l);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_CORE_SETUP_INT_H_ */
