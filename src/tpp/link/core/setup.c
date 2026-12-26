/**
 * @file setup.c
 * Stub of the setup module: every function returns TPP_LINK_E_UNSUPPORTED until the core is written (see setup.h).
 */
#include "tpp/link/core/setup.h"

#include "tpp/link/core/mem.h"

int32_t tpp_link_setup_build(tpp_link *l, uint8_t *out, uint32_t cap, uint32_t *len) {
    /* TODO(core): Builds my SETUP payload (spec.md section 8.5): NAMES (k = min(own n, peer n) with its digest)... */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(out);
    TPP_LINK_UNUSED(cap);
    TPP_LINK_UNUSED(len);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_setup_queue(tpp_link *l) {
    /* TODO(core): Queues my SETUP on channel 0 (on entering ESTABLISHED). */
    TPP_LINK_UNUSED(l);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_setup_receive(tpp_link *l, const uint8_t *payload, uint32_t len, uint32_t *status) {
    /* TODO(core): Processes the peer's SETUP (spec.md section 8.5): scans the TLVs left to right (first failure... */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(payload);
    TPP_LINK_UNUSED(len);
    TPP_LINK_UNUSED(status);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_setup_acked(tpp_link *l, uint32_t status) {
    /* TODO(core): My SETUP got its final status (OK sets setup_acked; MALFORMED, UNSUPPORTED or TOO_LARGE refuse it... */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(status);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_ctl_deliver(tpp_link *l, uint32_t opcode, const uint8_t *payload, uint32_t len, uint32_t *status) {
    /* TODO(core): Delivers a channel 0 opcode (SETUP, PING, CLOSE, others UNSUPPORTED) at completion; PING above 8... */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(opcode);
    TPP_LINK_UNUSED(payload);
    TPP_LINK_UNUSED(len);
    TPP_LINK_UNUSED(status);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_ctl_ping(tpp_link *l, void *user, tpp_link_result_fn on_result) {
    /* TODO(core): Queues a PING on channel 0 for tpp_link_ping, keeping user and on_result until it ends. */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(user);
    TPP_LINK_UNUSED(on_result);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_ctl_ping_done(tpp_link *l, uint32_t ack_status, int32_t lost) {
    /* TODO(core): The PING (if any) got its final status or the session was lost: runs on_result with the mapped... */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(ack_status);
    TPP_LINK_UNUSED(lost);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_names_check(const tpp_link *l, uint32_t id) {
    /* TODO(core): Checks an id against the agreed names (32..31+agreed count); UNKNOWN_ID otherwise. */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(id);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_names_digest(const tpp_link *l, uint32_t k, uint32_t *digest) {
    /* TODO(core): The digest of the first k entries of my table: names_prefix_digests[k], or names_digest for k =... */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(k);
    TPP_LINK_UNUSED(digest);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_codec_pick(tpp_link *l, const uint8_t *peer, uint32_t peer_len) {
    /* TODO(core): Picks the codec of each direction (spec.md section 9.2) from the peer's CODECS list; -1 for none. */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(peer);
    TPP_LINK_UNUSED(peer_len);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_codec_check(const tpp_link *l, uint32_t payload_len) {
    /* TODO(core): NO_CODEC when the codec of the sending direction is none and payload_len is above 0 (spec.md section... */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(payload_len);
    return TPP_LINK_E_UNSUPPORTED;
}
