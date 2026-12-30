// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/shared/handover.h
 * Hand-over from another task or an interrupt to the application's task (api.md
 * section 7.1): a bounded queue of fixed-size records, many producers and one consumer,
 * in caller memory. It is not an OS function and never waits for another producer: a
 * producer puts a record and then wakes the consumer (tpp_os_signal_wake). A slot that a
 * preempted producer has claimed and not yet published reads as empty to the consumer, so
 * every producer must wake it after its put. There are two implementations behind this
 * one interface, chosen at compile time (critical.h): lock-free with C11 atomics where
 * the CPU has lock-free 32-bit compare-and-swap (Cortex-M3 and up, M23, RISC-V with the A
 * extension, Xtensa LX7, posix), and, where it has not (Cortex-M0 and M0+, RISC-V without
 * A), the same queue whose few shared words are guarded by the critical section that the
 * platform supplies (tpp_link_critical_enter and _leave). The lock is never held while a
 * record is copied. No allocation, no globals, no libatomic.
 * @ingroup link_shared */
#ifndef TPP_LINK_DRIVERS_SHARED_HANDOVER_H_
#define TPP_LINK_DRIVERS_SHARED_HANDOVER_H_

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** The state of one queue: caller storage, aligned for a 64-bit integer or a pointer. A
 * zeroed one is an unmade queue. */
typedef union tpp_link_handover {
    uint64_t align_;  /**< only for the alignment */
    void *align_ptr_; /**< only for the alignment */
    /// the queue's state; the records are in the memory given to init
    uint8_t bytes[32];
} tpp_link_handover;

/**
 * Bytes of memory that a queue of slots records of at most record_bytes needs; align it
 to 8. 0 for bad arguments: slots must be a
 * power of two from 2 to 1024, record_bytes from 1 to 65535.
 @param slots the records it holds, a power of two @param record_bytes the largest record
 @return the bytes, or 0 for bad arguments */
uint32_t tpp_link_handover_memory_size(uint32_t slots, uint32_t record_bytes);

/**
 * Makes an empty queue over memory (aligned to 8, memory_len at least
 tpp_link_handover_memory_size); the queue keeps the pointer.
 * One task, before any put or get. OK, INVALID_ARGUMENT (null, memory not aligned, bad
 slots or record_bytes) or BUFFER_TOO_SMALL.
 @param q the queue @param memory the memory, aligned to 8 @param memory_len its bytes
 @param slots the records it holds, a power of two @param record_bytes the largest record
 @return TPP_LINK_OK, or an error code as above */
int32_t tpp_link_handover_init(tpp_link_handover *q, void *memory, uint32_t memory_len,
                               uint32_t slots, uint32_t record_bytes);

/**
 * Adds a copy of record (1 to record_bytes bytes). Any task and any interrupt, several at
 once; never blocks, never waits for another
 * producer. OK; WOULD_BLOCK when every slot is taken (nothing is lost or overwritten: the
 record is the caller's to keep or drop);
 * INVALID_ARGUMENT for a null, an empty or a too long record; BAD_STATE for a queue that
 was never made.
 @param q the queue @param record the record @param len its length, 1 to record_bytes
 @return TPP_LINK_OK, or an error code as above */
int32_t tpp_link_handover_put(tpp_link_handover *q, const void *record, uint32_t len);

/**
 * As tpp_link_handover_put, for one record that the caller holds in two parts: head
 (head_len bytes, at least 1) and then body (body_len bytes, may be 0, and body
 * may then be NULL), copied one after the other into the slot, so that no buffer for the
 whole record is needed on the caller's stack. The two lengths together are
 * at most record_bytes. The same results as put: OK; WOULD_BLOCK when every slot is taken
 (nothing is queued); INVALID_ARGUMENT for a null head, an empty head, a body
 * that is null with a length, or a record that is too long; BAD_STATE for a queue that
 was never made.
 @param q the queue @param head the first part @param head_len its length, at least 1
 @param body the second part @param body_len its length, may be 0 @return TPP_LINK_OK, or
 an error code as above */
int32_t tpp_link_handover_put2(tpp_link_handover *q, const void *head, uint32_t head_len,
                               const void *body, uint32_t body_len);

/**
 * Takes the oldest published record into record (cap bytes) and sets *len to its length;
 *len = 0 and OK when there is none now
 * (this includes a slot that a producer has claimed and not yet published). The one
 consumer task only. BUFFER_TOO_SMALL (the record
 * stays queued, *len is its length) when cap is smaller; INVALID_ARGUMENT for a null;
 BAD_STATE for a queue that was never made.
 * Records of one producer arrive in the order that producer put them.
 @param q the queue @param record receives the record @param cap the size of record
 @param len receives its length, 0 when none @return TPP_LINK_OK, or an error code as
 above */
int32_t tpp_link_handover_get(tpp_link_handover *q, void *record, uint32_t cap,
                              uint32_t *len);

#ifdef __cplusplus
}
#endif

#endif /* TPP_LINK_DRIVERS_SHARED_HANDOVER_H_ */
