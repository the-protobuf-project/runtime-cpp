// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/bluetooth/binding.h
 * The inside of the Bluetooth binding, for its own sources and no one else (C only: the
 * words that the stack's task and the application share are read and written with
 * tpp_link_word_load and _store of shared/word.h: the compiler's atomic builtins, or the
 * critical section of shared/critical.h on a CPU without lock-free 32-bit atomics, as
 * handover.c does). A binding lives in caller memory: this struct, then the record being
 * read, then the memory of the hand-over queue. The producers (the stack's callbacks)
 * touch only the sink, through tpp_bt_post; everything else belongs to the application's
 * task.
 * @ingroup link_bluetooth */
#ifndef TPP_LINK_DRIVERS_BLUETOOTH_BINDING_H_
#define TPP_LINK_DRIVERS_BLUETOOTH_BINDING_H_

#include <stdint.h>

#include "link/drivers/bluetooth/connect.h"
#include "link/drivers/bluetooth/port.h"
#include "link/drivers/conn/conn.h"
#include "link/drivers/shared/handover.h"
#include "link/platforms/os/os.h"

/** The smallest unit size of Bluetooth, and the size every connection starts at (spec.md
 * section 4.6). */
#define TPP_BT_UNIT_MIN 20u
/** The bytes of a record header. */
#define TPP_BT_HEAD ((uint32_t)sizeof(tpp_bt_record))

/** The part the producers use: the queue, the wake-up and two flags. */
struct tpp_bt_sink {
    tpp_link_handover queue; /**< the records */
    tpp_os_signal signal;    /**< wakes the application's task */
    /// 0 until a CONNECTED was posted, then 0x100 | its generation
    uint32_t latest;
    /// sticky: a record was refused because the queue was full
    uint32_t lost;
    /// the most payload bytes that a record keeps (the largest unit)
    uint32_t cap;
};

/** The notification of send: none open, one open (its NOTIFIED is not read yet), or
 * reported as taken. */
enum {
    TPP_BT_NOTE_NONE = 0, /**< none open */
    TPP_BT_NOTE_OPEN = 1, /**< one open, its NOTIFIED not read yet */
    TPP_BT_NOTE_DONE = 2  /**< reported as taken */
};

/** What tpp_bt_next stopped at. */
enum {
    TPP_BT_NONE = 0,  /**< nothing */
    TPP_BT_EVENT = 1, /**< an event to hand out */
    TPP_BT_UNIT = 2   /**< a unit to hand out */
};

/** The state of one binding (see the file comment). */
typedef struct tpp_bt_binding {
    tpp_bt_sink sink;  /**< shared with the stack's callbacks */
    tpp_bt_port *port; /**< the stack: own (connect) or the caller's (use) */
    tpp_bt_port own;   /**< connect: the state of the port */
    uint8_t *rec;      /**< the record being read: TPP_BT_HEAD + sink.cap bytes */
    /// ms: no new notification before it (the stack said "not now")
    uint64_t retry_at;
    /** @{ */ uint32_t max_unit, unit, told, refused;
    /**< the largest unit; the unit size of this connection; the size Link was last given;
     * the length of the unit last refused */ /** @} */
    /// bytes of the record in rec, 0 when none
    uint32_t pend;
    /** @{ */ uint32_t ev_kind, ev_unit;
    /**< the event to hand out next, 0 when none */ /** @} */
    /** @{ */ uint8_t gen, connected, subscribed, up, failed, reup, owns, pend_unit, note;
    /**< flags of the binding: the generation of the connection, connected, subscribed,
     * the link told up, failed, to be told up again, owns the port, a unit is pending,
     * the TPP_BT_NOTE_* state of send */ /** @} */
} tpp_bt_binding;

/** Reads the queue and moves the state until an event waits (TPP_BT_EVENT), a received
 * unit waits in rec (TPP_BT_UNIT) or nothing is left (TPP_BT_NONE). @param b the binding
 * @return TPP_BT_EVENT, TPP_BT_UNIT or TPP_BT_NONE: what it stopped at */
int tpp_bt_next(tpp_bt_binding *b);

/** Whether the application's task has something to do now: an event, a record, a lost
 * record; used by wait before it sleeps. @param b the binding @return non-zero when the
 * application's task has something to do now */
int tpp_bt_ready(tpp_bt_binding *b);

/** Ends the connection: reports the transport down (if it was up), and with connect asks
 * the port to disconnect. Until the central subscribes again (use) or the next connection
 * (connect) nothing is up. @param b the binding */
void tpp_bt_fail(tpp_bt_binding *b);

/** The binding in the slot of a conn (the slot holds its address). @param slot the slot
 * of the conn @return the binding in the slot of a conn (the slot holds its address) */
tpp_bt_binding *tpp_bt_of(void *slot);

/** Fills ops with the binding's send and receive and its four facts (BOUNDARIES,
 * INTEGRITY, ORDERED, RELIABLE); mtu is the largest unit. @param b the binding @param ops
 * receives the operations */
void tpp_bt_ops(tpp_bt_binding *b, tpp_link_transport_ops *ops);

/** Connect: the service, the binding, then the stack; the first refusal undoes what went
 * before. IO gives the stack's own code to os_error (hooks.c). @param b the binding
 * @param name the advertised name @param o the options @return TPP_LINK_OK, or the first
 * refusal */
int32_t tpp_bt_take_stack(tpp_bt_binding *b, const char *name,
                          const tpp_link_bluetooth_options *o);

/** The close of a conn (the slot holds the binding): connect stops the stack; both
 * unbind, so that no callback posts into memory that is being given back (hooks.c).
 * @param state the conn's slot */
void tpp_bt_close_slot(void *state);

#endif /* TPP_LINK_DRIVERS_BLUETOOTH_BINDING_H_ */
