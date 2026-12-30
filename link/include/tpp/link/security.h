// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/include/tpp/link/security.h
 * Link's own protection of a session (spec.md sections 3.7 and 10), built only with the
 * option TPP_LINK_SECURITY (Bazel: --//link:security=true; off by default). This header
 * declares what the application supplies (the crypto interface and the keys) and the few
 * calls that exist only in such a build. Link writes no cryptography: X25519,
 * ChaCha20-Poly1305, SHA-256 and HMAC-SHA-256 come from a library through
 * tpp_link_crypto; the core holds only the Noise state machine and the framing of spec.md
 * section 10.
 *
 * WARNING: this design needs an independent review before a product relies on it (spec.md
 * section 10). Nothing here has had one.
 *
 * Without the option the functions below are not defined, so a program that calls one
 * fails to link; nothing falls back to a plain session.
 * @ingroup link_abi */
#ifndef TPP_LINK_LINK_SECURITY_H_
#define TPP_LINK_LINK_SECURITY_H_

#include <stdint.h>

#include "tpp/link/types.h"

#ifdef __cplusplus
extern "C" {
#endif

/** ABI version of the structs of this header, (major << 16) | minor. */
#define TPP_LINK_SECURITY_ABI_VERSION 0x00010000u
/** Bytes of a key, a hash, an HMAC and an X25519 value. */
#define TPP_LINK_KEY_BYTES 32
/** Bytes of the authentication tag and of the ChaCha20-Poly1305 nonce. */
#define TPP_LINK_TAG_BYTES 16
/** Bytes of the ChaCha20-Poly1305 nonce. */
#define TPP_LINK_NONCE_BYTES 12

/** Crypto result: done. */
#define TPP_LINK_CRYPTO_OK 0
/** Crypto result: the library failed (no random source, bad length, out of memory). Link
 * never uses a partial output. */
#define TPP_LINK_CRYPTO_E_FAIL (-1)
/** Crypto result of open: the tag did not verify. Nothing may be written to the output.
 */
#define TPP_LINK_CRYPTO_E_AUTH (-2)
/** Crypto result of dh: the library rejected the peer's public value. */
#define TPP_LINK_CRYPTO_E_REJECTED (-3)

/**
 * The crypto interface: one struct of function pointers that the application fills (PSA
 * Crypto or Mbed TLS on a device, a test harness on a host). Every member is required;
 * tpp_link_security_enable refuses a struct with a NULL member. Every function returns
 * TPP_LINK_CRYPTO_OK or a TPP_LINK_CRYPTO_E_*. The functions are called from inside the
 * entry points of the link, one at a time, and must not call back into the link.
 */
typedef struct tpp_link_crypto {
    /** @{ */ uint32_t struct_size, abi_version;
    /**< the caller's sizeof and TPP_LINK_SECURITY_ABI_VERSION */ /** @} */
    /// passed to every function
    void *user;
    /** A fresh X25519 key pair (RFC 7748): priv from the platform's cryptographic random
     * generator, pub = X25519(priv, 9). Asked for once per handshake (spec.md
     * section 10.4). */
    int32_t (*keypair)(void *user, uint8_t priv[32], uint8_t pub[32]);
    /** out = X25519(priv, pub) (RFC 7748). May return E_REJECTED for a value it refuses;
     * may return the all-zero value, which Link rejects itself. */
    int32_t (*dh)(void *user, const uint8_t priv[32], const uint8_t pub[32],
                  uint8_t out[32]);
    /** out = SHA-256(a || b); either part may be empty (NULL with length 0). out may be
     * the buffer of a or of b: the input is read in full before out is written (MixHash
     * writes h over itself). */
    int32_t (*hash)(void *user, const uint8_t *a, uint32_t a_len, const uint8_t *b,
                    uint32_t b_len, uint8_t out[32]);
    /** out = HMAC-SHA-256(key, a || b) (RFC 2104); key_len is any length; either part may
     * be empty. out may be the buffer of key, of a or of b: the key and both parts are
     * read in full before out is written (the HKDF of Link keeps its temporary key in the
     * buffer of its last output). */
    int32_t (*hmac)(void *user, const uint8_t *key, uint32_t key_len, const uint8_t *a,
                    uint32_t a_len, const uint8_t *b, uint32_t b_len, uint8_t out[32]);
    /** ChaCha20-Poly1305 encrypt (RFC 8439): out holds len + 16 bytes (ciphertext, then
     * the tag). in and out may be the same buffer. */
    int32_t (*seal)(void *user, const uint8_t key[32], const uint8_t nonce[12],
                    const uint8_t *ad, uint32_t ad_len, const uint8_t *in, uint32_t len,
                    uint8_t *out);
    /** ChaCha20-Poly1305 decrypt: in holds len + 16 bytes (ciphertext, then the tag), out
     * receives len bytes; E_AUTH when the tag fails (then the content of out is
     * unspecified and Link ignores it). in and out may be the same buffer. */
    int32_t (*open)(void *user, const uint8_t key[32], const uint8_t nonce[12],
                    const uint8_t *ad, uint32_t ad_len, const uint8_t *in, uint32_t len,
                    uint8_t *out);
    /** Constant-time comparison of len bytes: 1 when equal, 0 when not (a negative value
     * is a failure of the library). */
    int32_t (*equal)(void *user, const uint8_t *a, const uint8_t *b, uint32_t len);
    /** Overwrites len bytes with zeros in a way the compiler cannot drop. */
    void (*wipe)(void *user, void *p, uint32_t len);
} tpp_link_crypto;

/** What a required side needs besides the crypto interface (spec.md section 10.4): the
 * pre-shared keys by key_id and the key_id of its own handshakes. */
typedef struct tpp_link_security {
    /** @{ */ uint32_t struct_size, abi_version;
    /**< the caller's sizeof and TPP_LINK_SECURITY_ABI_VERSION */ /** @} */
    /// the crypto interface; it must outlive the link; the struct is not copied
    const tpp_link_crypto *crypto;
    void *user; /**< passed to key_for */
    /** Writes the 32-byte pre-shared key of key_id (0..255) to key and returns
     * TPP_LINK_OK, or returns TPP_LINK_E_NOT_FOUND when there is none. Link never stores
     * or logs the key. */
    int32_t (*key_for)(void *user, uint32_t key_id, uint8_t key[32]);
    /// a buffer of the application that a SEALED packet is decrypted into; it must
    /// outlive the link (docs/security.md section 4)
    uint8_t *scratch;
    /// bytes at scratch: at least max_packet - 21 of the link's configuration (0 when
    /// max_packet is 21 or less)
    uint32_t scratch_len;
    /// the key_id of this side's own SECURE message when it is the initiator, 0..255
    /// (spec.md section 10.3)
    uint32_t key_id;
} tpp_link_security;

/** Event (spec.md section 8.6): a handshake was refused; arg = the final ACK status
 * (UNSUPPORTED 4, UNKNOWN_ID 3, MALFORMED 7, AUTH 8, TOO_LARGE 2). Once per session. */
#define TPP_LINK_EV_SECURITY_REFUSED 13
/** Event (spec.md section 8.2 step 3): this side is required and the peer's SECURE bit is
 * 0; no argument. Once per session. */
#define TPP_LINK_EV_SECURITY_DIFFERS 14
/** Lost reason (spec.md section 8.7): the counter of the sender was used up. */
#define TPP_LINK_LOST_SECURITY 7
/** Final ACK status AUTH (spec.md section 3.3), the answer to a SECURE message only. */
#define TPP_LINK_STATUS_AUTH 8

/** The four counters that a build with security adds to those of spec.md section 3.6, in
 * the order of section 13. */
typedef struct tpp_link_security_counters {
    /** @{ */ uint32_t struct_size, abi_version;
    /**< the caller's sizeof on input, the bytes filled on output */ /** @} */
    /** @{ */ uint32_t plain, no_keys, replay, auth;
    /**< PLAIN, NO_KEYS, REPLAY and AUTH (spec.md section 3.6) */ /** @} */
    /** @{ */ uint32_t reserved, reserved2;
    /**< zero; keep the count of uint32_t members even */ /** @} */
} tpp_link_security_counters;

/**
 * Makes this link a required side (spec.md section 10.2). Call it once, after
 tpp_link_init and before the first tpp_link_transport_up, while the state is CLOSED.
 * INVALID_ARGUMENT for a NULL link, struct, crypto member, key_for or scratch, a
 scratch_len that is too small or a key_id above 255; ABI_MISMATCH for a bad head;
 BAD_STATE when the link is not CLOSED or
 * is already required. The struct is copied (the crypto interface and the scratch buffer
 are not). Nothing is changed when it fails, and the link stays a side that is off.
 @param l the link @param cfg the security configuration @return TPP_LINK_OK, or an error
 code as above */
int32_t tpp_link_security_enable(tpp_link *l, const tpp_link_security *cfg);

/** Reads the four counters of a build with security; UNSUPPORTED when the counters are
 * built out; INVALID_ARGUMENT for NULL; ABI_MISMATCH for a bad head. @param l the link
 * @param out receives the counters @return TPP_LINK_OK, or an error code as above */
int32_t tpp_link_get_security_counters(const tpp_link *l,
                                       tpp_link_security_counters *out);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_LINK_SECURITY_H_ */
