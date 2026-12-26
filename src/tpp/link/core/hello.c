/**
 * @file hello.c
 * Stub of the hello module: every function returns TPP_LINK_E_UNSUPPORTED until the core is written (see hello.h).
 */
#include "tpp/link/core/hello.h"

#include "tpp/link/core/mem.h"

int32_t tpp_link_hello_up(tpp_link *l, uint32_t nonce) {
    /* TODO(core): Transport up from CLOSED (anything else is ignored with OK): takes nonce as my_nonce, state HELLO, a... */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(nonce);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_hello_down(tpp_link *l) {
    /* TODO(core): Transport down: the session-lost procedure with TRANSPORT_DOWN, then CLOSED at once. */
    TPP_LINK_UNUSED(l);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_hello_close(tpp_link *l, uint32_t reason) {
    /* TODO(core): Local close (spec.md section 8.5): clears everything with no EV_LOST; from ESTABLISHED or OPEN... */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(reason);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_hello_packet(tpp_link *l, const tpp_link_pkt *hello) {
    /* TODO(core): A valid HELLO arrived: steps 1 to 5 of spec.md section 8.2 (own nonce, restart test, version check... */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(hello);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_hello_stray(tpp_link *l) {
    /* TODO(core): A DATA or ACK packet arrived in state HELLO (the stray rule): a HELLO is pending, at most one per... */
    TPP_LINK_UNUSED(l);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_hello_timer(tpp_link *l) {
    /* TODO(core): The repeat timer of state HELLO: a HELLO is pending again and the interval doubles (500 ms to 4000 ms). */
    TPP_LINK_UNUSED(l);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_hello_pending(const tpp_link *l) {
    /* TODO(core): True (OK) when a HELLO is pending and may be sent now, NOT_FOUND otherwise. */
    TPP_LINK_UNUSED(l);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_hello_build(tpp_link *l, uint8_t *out, uint32_t cap, uint32_t *len) {
    /* TODO(core): Builds the pending HELLO at the moment it is taken (E = 1 in ESTABLISHED or OPEN, the echo of the... */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(out);
    TPP_LINK_UNUSED(cap);
    TPP_LINK_UNUSED(len);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_hello_build_close(tpp_link *l, uint8_t *out, uint32_t cap, uint32_t *len) {
    /* TODO(core): Builds the queued local CLOSE packet (control, channel 0 with opcode CLOSE, seq, the reason byte)... */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(out);
    TPP_LINK_UNUSED(cap);
    TPP_LINK_UNUSED(len);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_session_lose(tpp_link *l, uint32_t cause) {
    /* TODO(core): The session-lost procedure (spec.md section 8.7) with cause (a TPP_LINK_LOST_* value; 0 for a local... */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(cause);
    return TPP_LINK_E_UNSUPPORTED;
}

int32_t tpp_link_session_deadline(const tpp_link *l, uint32_t *when) {
    /* TODO(core): The earliest session timer (HELLO repeat in state HELLO, setup timeout), in wrapping milliseconds... */
    TPP_LINK_UNUSED(l);
    TPP_LINK_UNUSED(when);
    return TPP_LINK_E_UNSUPPORTED;
}
