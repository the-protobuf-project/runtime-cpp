// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/security/sec.h
 * Link's own protection as the rest of the core sees it (docs/security.md): the helpers
 * that every module may call, and the calls of the security library (spec.md
 * sections 3.7, 8.6 and 10). A build without TPP_LINK_SECURITY sees only
 * tpp_link_sec_required, which is the constant 0, so every hook folds away. The security
 * library depends on the data layer (it queues the SECURE messages), events and packets;
 * the session and the io layer call it and queue the SETUP. WARNING: independent review
 * needed (spec.md section 10).
 * @ingroup link_security */
#ifndef TPP_LINK_SECURITY_SEC_H_
#define TPP_LINK_SECURITY_SEC_H_

#include <stdint.h>

#include "tpp/link.h"
#include "tpp/link/core/packet/packet.h"
#include "tpp/link/core/state.h"

#if TPP_LINK_SECURITY

/** Bytes that a SEALED packet adds to its inner packet: control 1, counter 4, tag 16
 * (spec.md section 3.7). */
#define TPP_LINK_SEAL_BYTES 21u
/** Smallest usable packet size of a protected session: the 21 bytes and an inner packet
 * of 20 (spec.md section 10.3). */
#define TPP_LINK_SEAL_FLOOR 41u
/** The control byte of a SEALED packet: format 0, type 3, flags 0. */
#define TPP_LINK_SEAL_CONTROL 0x30u

#ifdef __cplusplus
extern "C" {
#endif

/** True when this side is required (spec.md section 10.2): tpp_link_security_enable was
 * called. An off side of a build with security is not. @param l the link @return 1 when
 * required, else 0 */
static inline int tpp_link_sec_required(const tpp_link *l) {
    return (l->sec.flags & TPP_LINK_SECF_REQUIRED) != 0u;
}

/** True when the handshake is done and the keys are held (a required side that is not
 * keyed seals nothing and processes no sealed packet). @param l the link @return 1 when
 * keyed, else 0 */
static inline int tpp_link_sec_keyed(const tpp_link *l) {
    return (l->sec.flags & TPP_LINK_SECF_KEYED) != 0u;
}

/** The packet size of a new message of channel ch and kind: size minus 21 when the side
 * is keyed, except for a SECURE message, which travels plain (spec.md sections 3.7
 * and 4.2). @param l the link @param ch the channel @param kind the kind of the message
 * @param size the usable packet size @return the packet size for the inner packet */
static inline uint32_t tpp_link_sec_size(const tpp_link *l, uint32_t ch, uint32_t kind,
                                         uint32_t size) {
    return (tpp_link_sec_keyed(l) && !(ch == 0u && kind == (uint32_t)TPP_LINK_OP_SECURE))
               ? size - TPP_LINK_SEAL_BYTES
               : size;
}

/** The packet size that a slot of channel ch and kind has to fit into when the usable
 * size becomes usable: usable minus 21 for a message that travels sealed (spec.md
 * section 4.2). @param l the link @param ch the channel @param kind the kind of the
 * message @param usable the usable packet size @return the packet size to fit into */
static inline uint32_t tpp_link_sec_room(const tpp_link *l, uint32_t ch, uint32_t kind,
                                         uint32_t usable) {
    return (tpp_link_sec_keyed(l) && !(ch == 0u && kind == (uint32_t)TPP_LINK_OP_SECURE))
               ? (usable > TPP_LINK_SEAL_BYTES ? usable - TPP_LINK_SEAL_BYTES : 0u)
               : usable;
}

/** True when a keyed session cannot make a packet any more: the usable size is below 41,
 * the unit floor (spec.md section 4.2). @param l the link @param usable the usable packet
 * size @return 1 when below the floor, else 0 */
static inline int tpp_link_sec_below_floor(const tpp_link *l, uint32_t usable) {
    return tpp_link_sec_keyed(l) && usable < TPP_LINK_SEAL_FLOOR;
}

/** Wipes the handshake, the keys, the counters and the replay window (spec.md
 * section 8.7), through the crypto interface; the configuration stays. keep_send keeps
 * the send key and counter, for the CLOSE of a local close. @param l the link
 * @param keep_send nonzero to keep the send key and counter */
void tpp_link_sec_clear(tpp_link *l, int keep_send);

/** HELLO bytes 1 and 10 to 17 of the peer, as received, for the prologue (hello_rx.c,
 * when the peer's HELLO is recorded). @param l the link @param hello the peer's HELLO */
void tpp_link_sec_peer(tpp_link *l, const tpp_link_pkt *hello);

/** Entering ESTABLISHED at a required side (spec.md sections 8.2 step 3 and 10.3):
 * SECURITY_DIFFERS, the roles, the unit floor, the own key, and for the initiator message
 * 1 queued. @param l the link */
void tpp_link_sec_established(tpp_link *l);

/** A SECURE message of the peer completed (channel 0, kind 3): runs the checks of spec.md
 * section 10.3 and the Noise step; *status is the final ACK status. Raises
 * SECURITY_REFUSED for a refusal. @param l the link @param payload the SECURE message
 * @param len the bytes at payload @param status receives the final ACK status @return
 * TPP_LINK_OK */
int32_t tpp_link_sec_deliver(tpp_link *l, const uint8_t *payload, uint32_t len,
                             uint32_t *status);

/** The own SECURE message ended with final ACK status: OK marks it acknowledged, one of
 * the five refusal statuses is a refusal (spec.md section 8.6). @param l the link
 * @param status the final ACK status */
void tpp_link_sec_acked(tpp_link *l, uint32_t status);

/** 1 once, when the SETUP of this side is due (keyed, the own SECURE message
 * acknowledged, no refusal): the caller queues it. @param l the link @return 1 when the
 * SETUP is due now, else 0 */
int tpp_link_sec_want_setup(tpp_link *l);

/** Channel 0 finished a message of kind: notes whether it was a SECURE message that
 * arrived plain (spec.md section 3.7, "the note"). @param l the link @param kind the kind
 * of the message */
void tpp_link_sec_finished(tpp_link *l, uint32_t kind);

/** Says whether the packet being processed arrived plain (1) or inside a SEALED packet
 * (0); the note needs it. @param l the link @param plain 1 for a plain packet, 0 for a
 * sealed one */
void tpp_link_sec_rx_plain(tpp_link *l, int plain);

/** The PLAIN rule of spec.md section 3.7 for a plain DATA or ACK packet in ESTABLISHED or
 * OPEN at a required side: 1 when it is processed, 0 when it is dropped (the caller
 * counts PLAIN). @param l the link @param p the plain packet @return 1 when it is
 * processed, 0 when it is dropped */
int tpp_link_sec_plain_ok(const tpp_link *l, const tpp_link_pkt *p);

/**
 * Checks 3 to 7 of the receiver of a SEALED packet (spec.md section 3.7) on the n bytes
 * at unit: not keyed (NO_KEYS), shorter than 24 (TRUNCATED), replay, tag, mark. Counts
 * the drop. OK: *inner is the opened inner packet (in the scratch buffer of the
 * application) and *inner_len its length. Another value: dropped.
 * @param l the link @param unit the SEALED packet @param n the bytes at unit @param inner
 * receives the inner packet @param inner_len receives its length @return TPP_LINK_OK when
 * opened; when dropped, TPP_LINK_E_BAD_STATE (not keyed) or TPP_LINK_E_INVALID_ARGUMENT
 */
int32_t tpp_link_sec_open(tpp_link *l, const uint8_t *unit, uint32_t n,
                          const uint8_t **inner, uint32_t *inner_len);

/**
 * The packet that the scheduler took, len bytes in buf (room bytes): a HELLO and the
 * packets of the handshake stay plain, every other packet of a keyed side is sealed in
 * place (*len grows by 21). OK; E_BAD_STATE when the session must be lost (the counter
 * would be FFFFFFFF, or the library failed to seal; the cause is TPP_LINK_LOST_SECURITY);
 * E_NOT_FOUND when the packet may not go out plain and cannot be sealed (a required side
 * that is not keyed never sends one): nothing is sent.
 * @param l the link @param buf the packet @param room the bytes at buf @param len the
 * packet length, grown when sealed @return TPP_LINK_OK, TPP_LINK_E_BAD_STATE or
 * TPP_LINK_E_NOT_FOUND
 */
int32_t tpp_link_sec_out(tpp_link *l, uint8_t *buf, uint32_t room, uint32_t *len);

/** The 36-byte prologue of spec.md section 10.3 for this session with key_id (the roles
 * by my_nonce, the HELLO parts as sent and as received). @param l the link @param key_id
 * the key id @param out receives the prologue */
void tpp_link_sec_prologue(const tpp_link *l, uint32_t key_id, uint8_t out[36]);

/** A SECURE message was refused with status (spec.md section 8.6): secure_refused is set,
 * every key is wiped, and SECURITY_REFUSED is raised once per session. @param l the link
 * @param status the final ACK status of the refusal */
void tpp_link_sec_refuse(tpp_link *l, uint32_t status);

/** The HELLO bytes 1 and 10 to 17 of this side as it sends them (hello_tx.c). @param l
 * the link @param out receives the 9 bytes */
void tpp_link_hello_own(const tpp_link *l, uint8_t out[9]);

#ifdef __cplusplus
}
#endif

#else /* TPP_LINK_SECURITY */

/** Without the option no side is required: the constant 0, so that every hook of a plain
 * build folds away. @param l the link @return 0 */
static inline int tpp_link_sec_required(const tpp_link *l) {
    (void)l;
    return 0;
}

#endif /* TPP_LINK_SECURITY */

#endif /* TPP_LINK_SECURITY_SEC_H_ */
