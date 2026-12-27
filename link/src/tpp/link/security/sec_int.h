/**
 * @file sec_int.h
 * What the files of the security library share: the SECURE message queue, the Noise status mapping and the keys. Nothing outside security/ includes it.
 */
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
/** Bytes of a SECURE message in suite 1: suite, key_id and a 48-byte Noise message (spec.md section 10.3). */
#define TPP_LINK_SEC_MSG 50u

/** Queues the SECURE message of key_id with the 48-byte Noise message msg on channel 0, kind 3, ACKREQ (seq of the next acknowledged message). */
int32_t tpp_link_sec_queue(tpp_link *l, uint32_t key_id, const uint8_t msg[48]);

/** The final ACK status that answers a failed Noise call (E_AUTH is AUTH, E_ARG is MALFORMED, E_CRYPTO is UNSUPPORTED: docs/security.md section 8). */
uint32_t tpp_link_sec_status(int32_t noise_rc);

/** Installs the two cipher keys of Split: wipes the handshake state, keeps k1 and k2 as the send and receive key by role, wipes the inputs, and marks the side keyed. */
void tpp_link_sec_keys(tpp_link *l, uint8_t k1[32], uint8_t k2[32]);

/** The initiator's start (spec.md section 10.3): the prologue, Noise start, the pre-shared key key, message 1 written and queued. A Noise status or a queue failure is returned as a negative code. */
int32_t tpp_link_sec_start(tpp_link *l, const uint8_t key[32]);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_SECURITY */

#endif /* TPP_LINK_SECURITY_SEC_INT_H_ */
