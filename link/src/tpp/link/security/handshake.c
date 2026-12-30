// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/src/tpp/link/security/handshake.c
 * The handshake of spec.md section 10.3 at the level of the session: what happens at
 * ESTABLISHED (the SECURE bit hint, the roles, the unit floor, the own key, message 1),
 * a refusal (section 8.6) and when the SETUP is due. The Noise steps of the two SECURE
 * messages are in hs_msg.c, the Noise object itself in noise*.c.
 * @ingroup link_security */
#include "tpp/link/security/sec_int.h"

#if TPP_LINK_SECURITY

#include "tpp/link/core/data/channel/chan_tx.h"
#include "tpp/link/core/events/events.h"
#include "tpp/link/core/layout.h"
#include "tpp/link/core/mem.h"

int32_t tpp_link_sec_queue(tpp_link *l, const uint8_t msg[50]) {
    tpp_link_tx_req r;
    uint32_t slot = 0u;
    memset(&r, 0, sizeof r);
    r.payload = msg;
    r.payload_len = TPP_LINK_SEC_MSG;
    r.channel = 0u;
    r.kind = (uint8_t)TPP_LINK_OP_SECURE;
    r.ackreq = 1u;
    return tpp_link_chtx_queue(l, &r, &slot);
}

void tpp_link_sec_refuse(tpp_link *l, uint32_t status) {
    tpp_link_sec *s = &l->sec;
    if (s->crypto != NULL) {
        s->crypto->wipe(
            s->crypto->user, &s->u,
            (uint32_t)sizeof s->u); /* a side with secure_refused is not keyed for the
                                       rest of the session (spec.md section 8.6) */
    }
    s->flags = (uint16_t)((s->flags | TPP_LINK_SECF_REFUSED) &
                          (uint16_t)~(TPP_LINK_SECF_KEYED | TPP_LINK_SECF_KEEP));
    if ((s->flags & TPP_LINK_SECF_REPORTED) == 0u) {
        s->flags = (uint16_t)(s->flags | TPP_LINK_SECF_REPORTED);
        (void)tpp_link_ev_raise(l, (uint32_t)TPP_LINK_EV_SECURITY_REFUSED,
                                (int32_t)status); /* once in a session, at once */
    }
}

/** The side does not start (the unit floor, a missing own key): it refuses and answers a
 * SECURE message of its peer with the same status. @param l the link @param status the
 * final ACK status of the refusal */
static void no_start(tpp_link *l, uint32_t status) {
    l->sec.flags = (uint16_t)(l->sec.flags | TPP_LINK_SECF_NO_START);
    l->sec.start_status = (uint8_t)status;
    tpp_link_sec_refuse(l, status);
}

void tpp_link_sec_established(tpp_link *l) {
    tpp_link_sec *s = &l->sec;
    uint32_t usable = 0u;
    int32_t rc;
    if ((s->peer[6] & 2u) ==
        0u) { /* the hint of spec.md section 8.2 step 3: the peer's SECURE bit is 0 */
        (void)tpp_link_ev_raise(l, (uint32_t)TPP_LINK_EV_SECURITY_DIFFERS, 0);
    }
    if (l->session.my_nonce >
        l->session.peer_nonce) { /* the larger nonce is the initiator; the two are never
                                    equal */
        s->flags = (uint16_t)(s->flags | TPP_LINK_SECF_INITIATOR);
    }
    (void)tpp_link_chtx_packet_size(l, &usable);
    if (usable <
        TPP_LINK_SEAL_FLOOR) { /* the unit floor is reported before a missing key */
        no_start(l, (uint32_t)TPP_LINK_AS_TOO_LARGE);
        return;
    }
    if ((s->flags & TPP_LINK_SECF_INITIATOR) == 0u) {
        return; /* the responder waits for message 1 */
    }
    rc = tpp_link_sec_start(
        l); /* the own key comes first, before the key pair is asked for */
    if (rc !=
        TPP_LINK_OK) { /* no key: UNKNOWN_ID; the library failed (no random source): this
                          side cannot do the suite, UNSUPPORTED; nothing goes out plain */
        no_start(l, (uint32_t)(rc == TPP_LINK_E_NOT_FOUND ? TPP_LINK_AS_UNKNOWN_ID
                                                          : TPP_LINK_AS_UNSUPPORTED));
    }
}

void tpp_link_sec_acked(tpp_link *l, uint32_t status) {
    if (status == (uint32_t)TPP_LINK_AS_OK) {
        l->sec.flags = (uint16_t)(l->sec.flags | TPP_LINK_SECF_OWN_ACKED);
    } else if (status == (uint32_t)TPP_LINK_AS_UNSUPPORTED ||
               status == (uint32_t)TPP_LINK_AS_UNKNOWN_ID ||
               status == (uint32_t)TPP_LINK_AS_MALFORMED ||
               status == (uint32_t)TPP_LINK_AS_AUTH ||
               status == (uint32_t)TPP_LINK_AS_TOO_LARGE) {
        tpp_link_sec_refuse(
            l, status); /* a refusal of the own SECURE message (spec.md section 8.6) */
    }
}

int tpp_link_sec_want_setup(tpp_link *l) {
    const uint16_t need = (uint16_t)(TPP_LINK_SECF_KEYED | TPP_LINK_SECF_OWN_ACKED);
    if ((l->sec.flags &
         (uint16_t)(need | TPP_LINK_SECF_REFUSED | TPP_LINK_SECF_SETUP_QUEUED)) == need) {
        l->sec.flags = (uint16_t)(l->sec.flags | TPP_LINK_SECF_SETUP_QUEUED);
        return 1;
    }
    return 0;
}

#endif /* TPP_LINK_SECURITY */
