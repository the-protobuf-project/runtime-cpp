// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/include/tpp/link/security/noise.h
 * The Noise handshake object of Link (spec.md section 10.1): the symmetric state and the
 * four messages of Noise_NNpsk0_25519_ChaChaPoly_SHA256, written from the Noise Protocol
 * Framework, revision 34, sections 5 and 9. It holds no cryptography: every primitive is
 * called through the tpp_link_crypto of the application (tpp/link/security.h). It knows
 * nothing of the link, so the Noise test vectors run against it alone (vectors/noise of
 * the link repository). The cipher state of this pattern never counts above 0: each
 * EncryptAndHash and DecryptAndHash follows a MixKey, so the handshake nonce is always 0.
 * WARNING: independent review needed (spec.md section 10).
 * @ingroup link_abi */
#ifndef TPP_LINK_SECURITY_NOISE_H_
#define TPP_LINK_SECURITY_NOISE_H_

#include <stdint.h>

#include "tpp/link/security.h"

#ifdef __cplusplus
extern "C" {
#endif

/** The protocol name of suite 1 (spec.md section 10.1), 36 ASCII bytes. */
#define TPP_LINK_NOISE_NAME "Noise_NNpsk0_25519_ChaChaPoly_SHA256"
/** Length of TPP_LINK_NOISE_NAME. */
#define TPP_LINK_NOISE_NAME_LEN 36u
/** Bytes of a public key, a tag and a hash. */
#define TPP_LINK_NOISE_PUB 32u

/** Results of the Noise functions. */
enum {
    TPP_LINK_NOISE_OK = 0,     /**< done */
    TPP_LINK_NOISE_E_ARG = -1, /**< a length or a buffer that cannot be right */
    /// the crypto interface failed (not a tag failure): answer as a side that cannot do
    /// the suite
    TPP_LINK_NOISE_E_CRYPTO = -2,
    TPP_LINK_NOISE_E_AUTH = -3 /**< a tag failed, or X25519 was rejected or gave 32 zero
                                  bytes: answer AUTH (spec.md section 10.3) */
};

/**
 * The handshake state: hash, chaining key, cipher key, own ephemeral private key and the
 * peer's ephemeral public key, 160 bytes in this order (the link keeps its two cipher
 * keys in the place of e and re after Split: docs/security.md section 7). h is the
 * handshake hash; after the last message it is the value of the Noise vectors. k holds a
 * key from tpp_link_noise_psk on: nothing is encrypted before it, as in every pattern
 * with the token psk first.
 */
typedef struct tpp_link_noise {
    /** @{ */ uint8_t h[32], ck[32], k[32], e[32], re[32];
    /**< the handshake hash, the chaining key, the cipher key, the own ephemeral private
     * key and the peer's ephemeral public key, in this order */ /** @} */
} tpp_link_noise;

/**
 * h = SHA-256 of the protocol name (36 bytes is more than 32, so it is hashed, not
 padded), ck = h, then MixHash(prologue). It sets only h and ck: the other fields are
 * as the caller left them (zero for a new state), so that the link can put the pre-shared
 key in e before it starts (tpp_link_noise_psk reads it from there and wipes it).
 @param n the handshake state @param c the crypto interface @param prologue the prologue
 @param len its length @return TPP_LINK_OK, or an error code as above */
int32_t tpp_link_noise_start(tpp_link_noise *n, const tpp_link_crypto *c,
                             const uint8_t *prologue, uint32_t len);

/** The token psk: MixKeyAndHash(psk) with the 32-byte pre-shared key. Both sides run it
 * first. @param n the handshake state @param c the crypto interface @param psk the
 * 32-byte pre-shared key @return TPP_LINK_OK, or an error of the crypto interface */
int32_t tpp_link_noise_psk(tpp_link_noise *n, const tpp_link_crypto *c,
                           const uint8_t psk[32]);

/**
 * A message as the writer: a key pair from the interface, out = e.public (32), then, when
 dh is not 0 (message 2), MixKey(DH(e, re)) (E_AUTH when X25519 rejects or gives
 * zeros), then EncryptAndHash(payload); *out_len = 48 + payload_len. After a failure the
 state is not to be used.
 @param n the handshake state @param c the crypto interface @param dh non-zero for message
 2, with the DH @param payload the payload @param payload_len its length @param out
 receives the message @param cap the size of out @param out_len receives its length
 @return a message as the writer */
int32_t tpp_link_noise_write(tpp_link_noise *n, const tpp_link_crypto *c, int dh,
                             const uint8_t *payload, uint32_t payload_len, uint8_t *out,
                             uint32_t cap, uint32_t *out_len);

/** A message as the reader: reads re (32 bytes), then, when dh is not 0 (message 2),
 * MixKey(DH(e, re)), then DecryptAndHash of the rest into payload (cap bytes);
 * *payload_len is its length. E_AUTH when the tag fails. @param n the handshake state
 * @param c the crypto interface @param dh non-zero for message 2, with the DH @param in
 * the message @param len its length @param payload receives the payload @param cap the
 * size of payload @param payload_len receives its length @return a message as the reader
 */
int32_t tpp_link_noise_read(tpp_link_noise *n, const tpp_link_crypto *c, int dh,
                            const uint8_t *in, uint32_t len, uint8_t *payload,
                            uint32_t cap, uint32_t *payload_len);

/** Message 1, initiator ("e"): tpp_link_noise_write without the DH. @param n the
 * handshake state @param c the crypto interface @param payload the payload
 * @param payload_len its length @param out receives the message @param cap the size of
 * out
 * @param out_len receives its length @return as tpp_link_noise_write */
static inline int32_t tpp_link_noise_write1(tpp_link_noise *n, const tpp_link_crypto *c,
                                            const uint8_t *payload, uint32_t payload_len,
                                            uint8_t *out, uint32_t cap,
                                            uint32_t *out_len) {
    return tpp_link_noise_write(n, c, 0, payload, payload_len, out, cap, out_len);
}

/** Message 1, responder: tpp_link_noise_read without the DH. @param n the handshake state
 * @param c the crypto interface @param in the message @param len its length
 * @param payload receives the payload @param cap the size of payload @param payload_len
 * receives its length @return as tpp_link_noise_read */
static inline int32_t tpp_link_noise_read1(tpp_link_noise *n, const tpp_link_crypto *c,
                                           const uint8_t *in, uint32_t len,
                                           uint8_t *payload, uint32_t cap,
                                           uint32_t *payload_len) {
    return tpp_link_noise_read(n, c, 0, in, len, payload, cap, payload_len);
}

/** Message 2, responder ("e, ee"): tpp_link_noise_write with the DH. @param n the
 * handshake state @param c the crypto interface @param payload the payload
 * @param payload_len its length @param out receives the message @param cap the size of
 * out
 * @param out_len receives its length @return as tpp_link_noise_write */
static inline int32_t tpp_link_noise_write2(tpp_link_noise *n, const tpp_link_crypto *c,
                                            const uint8_t *payload, uint32_t payload_len,
                                            uint8_t *out, uint32_t cap,
                                            uint32_t *out_len) {
    return tpp_link_noise_write(n, c, 1, payload, payload_len, out, cap, out_len);
}

/** Message 2, initiator: tpp_link_noise_read with the DH. @param n the handshake state
 * @param c the crypto interface @param in the message @param len its length
 * @param payload receives the payload @param cap the size of payload @param payload_len
 * receives its length @return as tpp_link_noise_read */
static inline int32_t tpp_link_noise_read2(tpp_link_noise *n, const tpp_link_crypto *c,
                                           const uint8_t *in, uint32_t len,
                                           uint8_t *payload, uint32_t cap,
                                           uint32_t *payload_len) {
    return tpp_link_noise_read(n, c, 1, in, len, payload, cap, payload_len);
}

/**
 * Split: k1, k2 = HKDF(ck, empty, 2); the initiator sends with k1 and receives with k2,
 the responder the reverse. ck and k are wiped; h stays; e was wiped after the DH
 * and re is the peer's public value. k1 and k2 may be the fields e and re of n (the link
 does that), and they must then be the whole of them.
 @param n the handshake state @param c the crypto interface @param k1 receives the first
 key @param k2 receives the second key @return TPP_LINK_OK, or an error code as above */
int32_t tpp_link_noise_split(tpp_link_noise *n, const tpp_link_crypto *c, uint8_t k1[32],
                             uint8_t k2[32]);

/** Wipes the whole state (h included) through the interface. @param n the handshake state
 * @param c the crypto interface */
void tpp_link_noise_wipe(tpp_link_noise *n, const tpp_link_crypto *c);

/** The ChaChaPoly nonce of Noise section 12.3 and spec.md section 3.7: 4 zero bytes, then
 * the counter as 64 bits little-endian. @param counter the counter of the packet
 * @param nonce receives the 12 bytes */
void tpp_link_noise_nonce(uint64_t counter, uint8_t nonce[12]);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_SECURITY_NOISE_H_ */
