// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/security/sec_int.h
 * What the files of the security library share: the SECURE message queue, the Noise
 * status mapping and the keys. Nothing outside security/ includes it.
 * @ingroup link_security */
#ifndef TPP_LINK_SECURITY_SEC_INT_H_
#define TPP_LINK_SECURITY_SEC_INT_H_

#include <stdint.h>

#include "tpp/link/security/sec.h"

#if TPP_LINK_SECURITY

#ifdef __cplusplus
extern "C" {
#endif

/** The suite of this specification (spec.md section 10.1). */
#define TPP_LINK_SEC_SUITE 1u
/** Bytes of a SECURE message in suite 1: suite, key_id and a 48-byte Noise message
 * (spec.md section 10.3). */
#define TPP_LINK_SEC_MSG 50u

/** Queues the 50-byte SECURE message msg (suite, key_id, the 48-byte Noise message) on
 * channel 0, kind 3, ACKREQ (seq of the next acknowledged message). The payload is
 * copied. @param l the link @param msg the SECURE message @return the result of the
 * queueing on channel 0 */
int32_t tpp_link_sec_queue(tpp_link *l, const uint8_t msg[50]);

/** The final ACK status that answers a failed Noise call (E_AUTH is AUTH, E_ARG is
 * MALFORMED, E_CRYPTO is UNSUPPORTED: docs/security.md section 8). @param noise_rc the
 * Noise status @return the final ACK status */
uint32_t tpp_link_sec_status(int32_t noise_rc);

/** After Split, which wrote the two cipher keys into u.k: wipes the handshake hash, the
 * last field of the Noise state that is left, starts the send counter at 0 and marks the
 * side keyed. @param l the link */
void tpp_link_sec_keys(tpp_link *l);

/** The initiator's start (spec.md section 10.3): the pre-shared key of its own key_id
 * (E_NOT_FOUND when the application has none, before any cryptography), the prologue,
 * Noise start, the key, message 1 written and queued. Another negative code is a Noise
 * status or a queue failure. @param l the link @return TPP_LINK_OK, TPP_LINK_E_NOT_FOUND,
 * a Noise status or a queue failure */
int32_t tpp_link_sec_start(tpp_link *l);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_SECURITY */

#endif /* TPP_LINK_SECURITY_SEC_INT_H_ */
