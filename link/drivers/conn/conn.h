/**
 * @file conn.h
 * The connection of a link to a transport, the same for every driver (api.md section 7). A tpp_link_conn is caller storage:
 * the link, the transport's operations, the driver's own state in a fixed slot and the pump state of link/drivers/shared.
 * A driver's connect function opens a transport it then owns, its use function borrows one the caller keeps; both fill a conn
 * and return the same type, so changing the transport changes one line (the model is runtime-go, streams: Connect and Use).
 * On any failure everything a factory opened is closed again and the conn is left zeroed. No allocation, no globals.
 */
#ifndef TPP_HOST_CONN_CONN_H_
#define TPP_HOST_CONN_CONN_H_

#include <stdint.h>

#include "link/drivers/shared/pump.h"
#include "tpp/link.h"
#include "tpp/link/transport.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Bytes of the slot of a conn in which the driver keeps its state; each driver static-asserts that its state fits. */
#define TPP_LINK_CONN_SLOT_BYTES 64u

/** The slot: raw bytes aligned for a 64-bit integer or a pointer. */
typedef union tpp_link_conn_slot {
    uint64_t align_;                     /* only for the alignment */
    void *align_ptr_;                    /* only for the alignment */
    uint8_t bytes[TPP_LINK_CONN_SLOT_BYTES];
} tpp_link_conn_slot;

/** A link joined to a transport; caller storage. A zeroed conn is empty. Fields are set by the functions below, never by hand. */
typedef struct tpp_link_conn {
    uint32_t struct_size, abi_version;   /* sizeof and TPP_LINK_ABI_VERSION, written by the factory; 0 while empty */
    tpp_link *link;                      /* the link in the caller's memory; NULL for a conn that only holds a transport (C++) */
    void *nonce_user;                    /* config.user, for nonce */
    uint32_t (*nonce)(void *user);       /* config.nonce, else the driver's; NULL when neither gave one */
    void (*close_fn)(void *state);       /* the driver's close, given the slot; run by tpp_link_conn_close when owned */
    uint8_t *line;                       /* one more wire unit of the caller's memory, for a driver that buffers (serial); or NULL */
    uint64_t last_ms;                    /* the time of the latest step: the time of the CLOSE that closing sends */
    uint32_t line_cap, owned;            /* its size; non-zero when connect opened the transport (use: zero) */
    uint32_t started, reserved;          /* the first step has started the handshake; zero */
    tpp_link_transport_ops ops;          /* the transport's operations and facts */
    tpp_host_pump pump;                  /* the step of the application loop */
    tpp_link_conn_slot slot;             /* the driver's state */
} tpp_link_conn;

#if UINTPTR_MAX == 0xFFFFFFFFFFFFFFFFu
TPP_LINK_STATIC_ASSERT(sizeof(tpp_link_conn) == 320, "conn is 320 bytes on 64 bits");
#elif UINTPTR_MAX == 0xFFFFFFFFu
TPP_LINK_STATIC_ASSERT(sizeof(tpp_link_conn) == 264, "conn is 264 bytes on 32 bits (a 64-bit integer aligned to 8: Cortex-M, RV32)");
#endif

/**
 * Bytes of caller memory a factory needs for config: the link state, the receive buffer, the send buffer and one more wire unit
 * (used by serial only). An upper bound for every driver and every set of transport facts; 0 if config is invalid. Align the memory to TPP_LINK_ALIGN.
 */
uint32_t tpp_link_conn_memory_size(const tpp_link_config *config);

/** The link of a conn, for every tpp_link_* call; NULL for an empty conn. */
tpp_link *tpp_link_conn_link(const tpp_link_conn *conn);

/**
 * One step of the application loop for any transport: the first step starts the handshake; then receive, tick and send. *next_ms (may be NULL)
 * is when to come back (now_ms + 1 while a unit is held back, else tpp_link_next_deadline). Returns OK, or the first negative error met.
 * The nonce of the first handshake is asked of conn->nonce, the source of the configuration or else the driver's. Nothing is made up:
 * a conn with no source at all (neither gave one) answers INVALID_ARGUMENT at the first step, and a source that gives 0 has no value and the
 * first step answers IO; in both the handshake is not started, the link is not touched and the next step tries again.
 */
int32_t tpp_link_conn_step(tpp_link_conn *conn, uint64_t now_ms, uint64_t *next_ms);

/**
 * End the link and close what connect opened (never what use was given); the conn is zeroed. Harmless on an empty conn, harmless twice.
 * First the link is asked to close (tpp_link_close, reason 0, at the time of the latest step) and the units it then hands out are offered to the
 * transport once each, so that the CLOSE leaves when the transport takes it without blocking; a refusal ends the attempt, nothing waits.
 */
void tpp_link_conn_close(tpp_link_conn *conn);

/* ---- for drivers: the parts a factory is made of ---- */

/**
 * First part of a factory. Zeroes conn, then checks the configuration against the transport's facts: ORDERED and RELIABLE in config.transport_flags are
 * required, so a missing one is UNSUPPORTED and goes to *missing when it is not NULL, and so is a config.mtu above mtu. BOUNDARIES and INTEGRITY are never
 * required: Link adds the framing and the checksum itself. Cuts memory into the link state, the
 * receive and send buffers and conn->line, and starts the link with flags and config.mtu. The nonce source is config.nonce as it is (a caller's source is used
 * as given); when it is NULL, fallback, the default of the driver (a host driver gives tpp_host_nonce of link/drivers/shared/nonce.h; may be NULL): the conn and
 * the core, which asks it for every restart of the handshake, are given the same one. With neither, the conn has none and its first step refuses.
 * The conn is then begun and owns nothing; undo it with tpp_link_conn_close.
 * INVALID_ARGUMENT (null, bad configuration, memory not aligned), ABI_MISMATCH, BUFFER_TOO_SMALL or what tpp_link_init says. On failure conn is zeroed.
 */
int32_t tpp_link_conn_begin(tpp_link_conn *conn, const tpp_link_config *config, uint32_t mtu, uint32_t flags, uint32_t (*fallback)(void *user),
                            uint32_t *missing, void *memory, uint32_t memory_len);

/** Last part of a factory, after the driver bound its transport: starts the pump over conn->ops. On failure the conn is closed and zeroed. */
int32_t tpp_link_conn_finish(tpp_link_conn *conn);

/** What a driver's open and borrow functions end with: the conn takes ops, the driver's close and whether it owns the transport (a close of the slot). */
void tpp_link_conn_bind(tpp_link_conn *conn, const tpp_link_transport_ops *ops, void (*close_fn)(void *state), int owned);

/** What a factory returns on failure: closes whatever was bound, zeroes conn, stores *missing and the errno in the places the caller gave (each may be NULL). */
int32_t tpp_link_conn_fail(tpp_link_conn *conn, int32_t rc, uint32_t *missing, uint32_t lacking, int *os_error, int err);

#ifdef __cplusplus
}
#endif

#endif /* TPP_HOST_CONN_CONN_H_ */
