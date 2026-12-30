// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/conn/conn.h
 * The connection of a link to a transport, the same for every driver (api.md section 7).
 * A tpp_link_conn is caller storage: the link, the transport's operations, the driver's
 * own state in a fixed slot and the pump state of link/drivers/shared. A driver's connect
 * function opens a transport it then owns, its use function borrows one the caller keeps;
 * both fill a conn and return the same type, so changing the transport changes one line
 * (the model is runtime-go, streams: Connect and Use). On any failure everything a
 * factory opened is closed again and the conn is left zeroed. No allocation, no globals.
 * @ingroup link_conn */
#ifndef TPP_HOST_CONN_CONN_H_
#define TPP_HOST_CONN_CONN_H_

#include <stdint.h>

#include "link/drivers/shared/pump.h"
#include "tpp/link.h"
#include "tpp/link/transport.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Bytes of the slot of a conn in which the driver keeps its state; each driver
 * static-asserts that its state fits. */
#define TPP_LINK_CONN_SLOT_BYTES 64u

/** The slot: raw bytes aligned for a 64-bit integer or a pointer. */
typedef union tpp_link_conn_slot {
    uint64_t align_;                         /**< only for the alignment */
    void *align_ptr_;                        /**< only for the alignment */
    uint8_t bytes[TPP_LINK_CONN_SLOT_BYTES]; /**< the bytes of the driver's state */
} tpp_link_conn_slot;

/** An event of the transport (the events hook): it is up; unit = the unit size now. */
#define TPP_LINK_CONN_UP 1
/** An event of the transport: it is down; unit is not used. */
#define TPP_LINK_CONN_DOWN 2
/** An event of the transport: the unit size changed; unit = the new one. */
#define TPP_LINK_CONN_UNIT 3

/** One event of the transport: its kind (TPP_LINK_CONN_*) and the unit size that goes
 * with it. */
typedef struct tpp_link_conn_event {
    /** @{ */ uint32_t kind, unit;
    /**< TPP_LINK_CONN_UP, _DOWN or _UNIT; the unit size in bytes (UP, UNIT) */ /** @}
                                                                                 */
} tpp_link_conn_event;

/** The three optional hooks of a driver (api.md sections 7.1 and 7.2): portable, no OS. A
 * driver keeps the table static const; state is the slot of the conn, as for close. */
typedef struct tpp_link_conn_hooks {
    /** @{ */ uint32_t struct_size, abi_version;
    /**< sizeof and TPP_LINK_ABI_VERSION */ /** @} */
    /** 1: *event is filled; 0: none now; below 0: an error. Called by the application's
     * task, from tpp_link_conn_step, never from another. */
    int32_t (*events)(void *state, tpp_link_conn_event *event);
    /** Sleeps until bytes may be there or until_ms (UINT64_MAX: for ever); OK, also when
     * it returns early, never late. */
    int32_t (*wait)(void *state, uint64_t until_ms);
    /**
     * Ends a sleep of this driver's wait, or the next one, from outside (api.md
     * section 7.2): the application's task, another task or an interrupt handler. OK;
     * UNSUPPORTED when the driver has no signal to wake (the application gave none). It
     * allocates nothing and takes no lock beyond the OS port's critical section. A table
     * that ends before this member (struct_size below sizeof) is taken, with no wake.
     */
    int32_t (*wake)(void *state);
} tpp_link_conn_hooks;

/** A link joined to a transport; caller storage. A zeroed conn is empty. Fields are set
 * by the functions below, never by hand. */
typedef struct tpp_link_conn {
    /** @{ */ uint32_t struct_size, abi_version;
    /**< sizeof and TPP_LINK_ABI_VERSION, written by the factory; 0 while empty */ /** @}
                                                                                    */
    /// the link in the caller's memory; NULL for a conn that only holds a transport (C++)
    tpp_link *link;
    void *nonce_user; /**< config.user, for nonce */
    /// config.nonce, else the driver's; NULL when neither gave one
    uint32_t (*nonce)(void *user);
    /// the driver's close, given the slot; run by tpp_link_conn_close when owned
    void (*close_fn)(void *state);
    /// one more wire unit of the caller's memory, for a driver that buffers (serial); or
    /// NULL
    uint8_t *line;
    /// the driver's hooks (tpp_link_conn_hook), or NULL
    const tpp_link_conn_hooks *hooks;
    /// the time of the latest step: the time of the CLOSE that closing sends
    uint64_t last_ms;
    /** @{ */ uint32_t line_cap, owned;
    /**< its size; non-zero when connect opened the transport (use: zero) */ /** @} */
    /// no events hook: the first step has started the handshake
    uint32_t started;
    /// events hook: the unit size of an UP that waits for a nonce, else zero
    uint32_t pending_unit;
    tpp_link_transport_ops ops; /**< the transport's operations and facts */
    tpp_host_pump pump;         /**< the step of the application loop */
    tpp_link_conn_slot slot;    /**< the driver's state */
} tpp_link_conn;

#if UINTPTR_MAX == 0xFFFFFFFFFFFFFFFFu
TPP_LINK_STATIC_ASSERT(sizeof(tpp_link_conn) == 328, "conn is 328 bytes on 64 bits");
#elif UINTPTR_MAX == 0xFFFFFFFFu
TPP_LINK_STATIC_ASSERT(
    sizeof(tpp_link_conn) == 264,
    "conn is 264 bytes on 32 bits (a 64-bit integer aligned to 8: Cortex-M, RV32)");
#endif

/**
 * Bytes of caller memory a factory needs for config: the link state, the receive buffer,
 the send buffer and one more wire unit
 * (used by serial only). An upper bound for every driver and every set of transport
 facts; 0 if config is invalid. Align the memory to TPP_LINK_ALIGN.
 @param config the configuration @return the bytes, or 0 when the configuration is invalid
 */
uint32_t tpp_link_conn_memory_size(const tpp_link_config *config);

/** The link of a conn, for every tpp_link_* call; NULL for an empty conn. @param conn the
 * connection @return the link, or NULL for an empty conn */
tpp_link *tpp_link_conn_link(const tpp_link_conn *conn);

/**
 * One step of the application loop for any transport: the first step starts the
 handshake; then receive, tick and send. With an events hook
 * (tpp_link_conn_hook) the first step starts nothing: the driver's events do. UP: the
 nonce as below, then tpp_link_set_mtu(unit), then tpp_link_transport_up.
 * DOWN: tpp_link_transport_down. UNIT: tpp_link_set_mtu. Then the pump, then events again
 (an events call that gave no event is followed by one more pump: a pump is the last call
 of a step); each further event starts another round, at most 16 per step (then
 * *next_ms is now_ms). An UP whose nonce cannot be had stays for the next step, the link
 is not touched and *next_ms is now_ms + 100; an event of another kind
 * than the three, or an error of the link or the hook, is returned when the step ends.
 *next_ms (may be NULL)
 * is when to come back (now_ms + 1 while a unit is held back, else
 tpp_link_next_deadline). Returns OK, or the first negative error met.
 * The nonce of the first handshake is asked of conn->nonce, the source of the
 configuration or else the driver's. Nothing is made up:
 * a conn with no source at all (neither gave one) answers INVALID_ARGUMENT at the first
 step, and a source that gives 0 has no value and the
 * first step answers IO; in both the handshake is not started, the link is not touched
 and the next step tries again.
 @param conn the connection @param now_ms the time now, in ms @param next_ms receives when
 to step again, in ms @return TPP_LINK_OK, or an error code as above */
int32_t tpp_link_conn_step(tpp_link_conn *conn, uint64_t now_ms, uint64_t *next_ms);

/**
 * End the link and close what connect opened (never what use was given); the conn is
 zeroed. Harmless on an empty conn, harmless twice.
 * First the link is asked to close (tpp_link_close, reason 0, at the time of the latest
 step) and the units it then hands out are offered to the
 * transport once each, so that the CLOSE leaves when the transport takes it without
 blocking; a refusal ends the attempt, nothing waits.
 @param conn the connection */
void tpp_link_conn_close(tpp_link_conn *conn);

/* ---- for drivers: the parts a factory is made of ---- */

/**
 * First part of a factory. Zeroes conn, then checks the configuration against the
 transport's facts: ORDERED and RELIABLE in config.transport_flags are
 * required, so a missing one is UNSUPPORTED and goes to *missing when it is not NULL, and
 so is a config.mtu above mtu. BOUNDARIES and INTEGRITY are never
 * required: Link adds the framing and the checksum itself. Cuts memory into the link
 state, the
 * receive and send buffers and conn->line, and starts the link with flags and config.mtu.
 The nonce source is config.nonce as it is (a caller's source is used
 * as given); when it is NULL, fallback, the default of the driver (a driver gives
 TPP_BOARD_NONCE of its board's board.h; may be NULL): the conn and
 * the core, which asks it for every restart of the handshake, are given the same one.
 With neither, the conn has none and its first step refuses.
 * The conn is then begun and owns nothing; undo it with tpp_link_conn_close.
 * INVALID_ARGUMENT (null, bad configuration, memory not aligned), ABI_MISMATCH,
 BUFFER_TOO_SMALL or what tpp_link_init says. On failure conn is zeroed.
 @param conn the connection @param config the configuration @param mtu the unit size of
 the transport @param flags the TPP_LINK_T_* facts of the transport @param fallback the
 driver's nonce source, used when config has none @param missing receives the facts that
 are missing, or NULL @param memory the caller memory, tpp_link_conn_memory_size bytes
 @param memory_len the bytes at memory @return TPP_LINK_OK, or an error code as above */
int32_t tpp_link_conn_begin(tpp_link_conn *conn, const tpp_link_config *config,
                            uint32_t mtu, uint32_t flags,
                            uint32_t (*fallback)(void *user), uint32_t *missing,
                            void *memory, uint32_t memory_len);

/**
 * What a driver's attach function does after the bind: gives the conn its hooks (static
 const, kept by pointer until close). A NULL, a table that ends before wait
 * (a table without wake is taken: wake is then NULL) or of another major version leaves
 the conn without hooks. Empty conn: nothing.
 @param conn the connection @param hooks the hooks, kept by pointer until close */
void tpp_link_conn_hook(tpp_link_conn *conn, const tpp_link_conn_hooks *hooks);

/** Sleeps until bytes may be there or until_ms (UINT64_MAX: for ever); OK, also when it
 * returns early, never late. UNSUPPORTED, and nothing slept, without a wait hook;
 * INVALID_ARGUMENT for an empty conn. @param conn the connection @param until_ms the time
 * to wake at the latest, in ms @return TPP_LINK_OK, or an error code as above */
int32_t tpp_link_conn_wait(tpp_link_conn *conn, uint64_t until_ms);

/**
 * Ends a tpp_link_conn_wait that sleeps, or the next one, from outside: any task and any
 interrupt handler (api.md section 7.2). The wait then returns OK, as when it
 * returns early. A wake that finds nobody waiting is kept and ends the next wait at once;
 two wakes before a wait end one wait; a wake during a wait ends only that wait.
 * No allocation, no lock beyond the OS port's critical section. OK; UNSUPPORTED without a
 wake hook, or when no signal was given to the driver (bare metal, memory
 * without wake_signal); INVALID_ARGUMENT for a NULL or an empty conn. Closing the conn
 while this runs is a race of the application: stop the interrupt first.
 @param conn the connection @return TPP_LINK_OK, or an error code as above */
int32_t tpp_link_conn_wake(tpp_link_conn *conn);

/** Last part of a factory, after the driver bound its transport: starts the pump over
 * conn->ops. On failure the conn is closed and zeroed. @param conn the connection @return
 * TPP_LINK_OK, or an error code as above */
int32_t tpp_link_conn_finish(tpp_link_conn *conn);

/** What a driver's open and borrow functions end with: the conn takes ops, the driver's
 * close and whether it owns the transport (a close of the slot). @param conn the
 * connection @param ops the operations of the transport @param close_fn the driver's
 * close of the slot @param owned non-zero when the conn owns the transport */
void tpp_link_conn_bind(tpp_link_conn *conn, const tpp_link_transport_ops *ops,
                        void (*close_fn)(void *state), int owned);

/** What a factory returns on failure: closes whatever was bound, zeroes conn, stores
 * *missing and the errno in the places the caller gave (each may be NULL). @param conn
 * the connection @param rc the error to return @param missing receives lacking, or NULL
 * @param lacking the facts that were missing @param os_error receives err, or NULL
 * @param err the errno of the failure @return rc */
int32_t tpp_link_conn_fail(tpp_link_conn *conn, int32_t rc, uint32_t *missing,
                           uint32_t lacking, int *os_error, int err);

#ifdef __cplusplus
}
#endif

#endif /* TPP_HOST_CONN_CONN_H_ */
