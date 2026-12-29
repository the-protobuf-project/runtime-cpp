// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/include/tpp/link/security/sec_state.h
 * The state of Link's own protection in one link (docs/security.md section 7): what struct tpp_link holds in a build with TPP_LINK_SECURITY. Only state.h includes it.
 * One struct, no allocation: the application's pointers, the flags of the handshake, the counters and the replay window, and one union that holds the Noise
 * handshake until Split and the two cipher keys after it. The state block is the caller's memory (state.h), so the keys sit in it and are wiped by tpp_link_sec_clear.
 * WARNING: independent review needed (spec.md section 10).
 * @ingroup link_abi */
#ifndef TPP_LINK_SECURITY_SEC_STATE_H_
#define TPP_LINK_SECURITY_SEC_STATE_H_

#include <stdint.h>

#include "tpp/link/core/options.h"
#if TPP_LINK_SECURITY
#include "tpp/link/security.h"
#include "tpp/link/security/noise.h"

/** Bits of tpp_link_sec.flags. */
enum {
    TPP_LINK_SECF_REQUIRED = 0x0001,   /**< this side is required (tpp_link_security_enable ran): set for the life of the link */
    TPP_LINK_SECF_KEYED = 0x0002,      /**< the handshake is done and the two keys are in u.k */
    TPP_LINK_SECF_REFUSED = 0x0004,    /**< secure_refused of spec.md section 8.6 */
    TPP_LINK_SECF_INITIATOR = 0x0008,  /**< this side is the Noise initiator of the session (the larger my_nonce) */
    TPP_LINK_SECF_SENT1 = 0x0010,      /**< the initiator has taken a packet of its message 1 */
    TPP_LINK_SECF_OWN_ACKED = 0x0020,  /**< the own SECURE message has final ACK OK */
    TPP_LINK_SECF_SETUP_QUEUED = 0x0040, /**< the SETUP of this side was queued (or is not due any more) */
    TPP_LINK_SECF_NOTE = 0x0080,       /**< the last message that channel 0 finished was a SECURE message that arrived plain (spec.md section 3.7) */
    TPP_LINK_SECF_REPORTED = 0x0100,   /**< SECURITY_REFUSED was raised in this session */
    TPP_LINK_SECF_NO_START = 0x0200,   /**< the side did not start (unit floor, own key): it answers with start_status */
    TPP_LINK_SECF_SEEN = 0x0800,       /**< the replay window has accepted a counter */
    TPP_LINK_SECF_RX_PLAIN = 0x1000,   /**< the packet that is being processed arrived plain (set by the receive pipeline) */
    TPP_LINK_SECF_KEEP = 0x2000        /**< the keys are kept after a local close until the CLOSE is taken (spec.md section 8.5) */
};

/** The protection state of one link: about 210 bytes on a 32-bit target. The two cipher keys take the place of e and re of the Noise state (hs_msg.c asserts it). */
typedef struct tpp_link_sec {
    const tpp_link_crypto *crypto;     /**< the application's crypto interface; NULL until tpp_link_security_enable */
    int32_t (*key_for)(void *user, uint32_t key_id, uint8_t key[32]);  /**< the application's key lookup */
    void *user;                        /**< passed to key_for */
    uint8_t *scratch;                  /**< the application's buffer that a SEALED packet is opened into: max_packet - 21 bytes at least */
    uint32_t send_ctr;                 /**< the counter of the next SEALED packet that this side takes */
    uint32_t replay_hi;                /**< the highest counter accepted (valid with SECF_SEEN) */
    uint32_t replay_map[2];            /**< the 64-bit map of spec.md section 3.7: bit k (word k / 32, bit k % 32) says that replay_hi - 1 - k was accepted */
    uint16_t flags;                    /**< TPP_LINK_SECF_* */
    /** @{ */ uint8_t key_id, start_status;      /**< key_id of this side's own handshakes; the final ACK status of a side that did not start */ /** @} */
    uint8_t peer[9];                   /**< HELLO bytes 1 and 10 to 17 of the peer as received (the prologue of spec.md section 10.3) */
    uint8_t spare[3];  /**< zero; pads peer to a multiple of 4 */
    union {
        tpp_link_noise hs;             /**< the Noise state until Split */
        struct {
            uint8_t pad[96];             /**< h, ck and k of the Noise state: not used after Split */
            /** @{ */ uint8_t send[32], recv[32];  /**< the key of each direction after Split, in the place of e and re */ /** @} */
        } k;  /**< the keys of the two directions after Split */
    } u;  /**< the Noise state, then the two keys in its place */
} tpp_link_sec;

#endif /* TPP_LINK_SECURITY */

#endif /* TPP_LINK_SECURITY_SEC_STATE_H_ */
