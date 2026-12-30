// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/os/freertos/qemu/test_handover.c The hand-over queue: records
 * from two tasks and from an interrupt reach this task once each, in the order of their
 * producer; it sleeps on its signal. @ingroup link_os */
#include <stddef.h>

#include "FreeRTOS.h"
#include "board.h"
#include "link/drivers/shared/handover.h"
#include "task.h"
#include "test.h"
#include "tpp/link/codes.h"

#define SLOTS 8u      ///< The records that the queue holds.
#define PRODUCERS 3u  ///< The producers: 0 and 1 are tasks, 2 is the timer interrupt.

/** One record of the queue: who put it, and its place in that producer's sequence. */
typedef struct record {
    uint32_t producer;  ///< the producer, below PRODUCERS
    uint32_t seq;       ///< 0 for its first record, then one more each
} record;

/// The records that each producer puts.
static const uint32_t total[PRODUCERS] = {200u, 150u, 100u};
/// The memory of the queue, with room to spare.
static uint64_t memory[(SLOTS * (sizeof(record) + 8u)) / 8u + 8u];
/// The hand-over queue under test.
static tpp_link_handover queue;
/// The control blocks of the two producer tasks.
static StaticTask_t tcb[2];
/// The stacks of the two producer tasks.
static StackType_t stack[2][256];
/// The sequence number of the next record of the interrupt.
static volatile uint32_t isr_next;
/// The puts that the full queue refused.
static volatile uint32_t full_hits;

/** Puts one record and wakes the consumer; false when the queue is full. @param producer
 * the producer @param seq the record's number in its sequence @param in_isr non-zero in
 * an interrupt @return 1 when the record was put, 0 when the queue was full */
static int put_and_wake(uint32_t producer, uint32_t seq, int in_isr) {
    const record r = {producer, seq};
    if (tpp_link_handover_put(&queue, &r, sizeof r) != TPP_LINK_OK) {
        full_hits++;
        return 0;
    }
    if (in_isr) {
        tpp_os_signal_wake_from_isr(&test_sig);
    } else {
        tpp_os_signal_wake(&test_sig);
    }
    return 1;
}

/** A producer task (the priority is the task's, and decides who preempts whom): its
 * records in order; a full queue is retried a tick later. @param arg the number of the
 * producer, 0 or 1 */
static void producer_main(void *arg) {
    const uint32_t id = (uint32_t)(uintptr_t)arg;
    for (uint32_t seq = 0u; seq < total[id];) {
        if (put_and_wake(id, seq, 0)) {
            seq++;
            if (id == 0u && seq % 16u == 0u) {
                vTaskDelay(1); /* lets the others, and the interrupt, in between bursts */
            }
        } else {
            vTaskDelay(1);
        }
    }
    vTaskSuspend(NULL);
}

/** The interrupt: one record per millisecond. */
static void hook_producer(void) {
    if (isr_next >= total[2]) {
        board_timer_stop();
    } else if (put_and_wake(2u, isr_next, 1)) {
        isr_next++;
    }
}

void test_handover(void) {
    uint32_t expect[PRODUCERS] = {0u, 0u, 0u}, got = 0u, bad = 0u, sleeps = 0u,
             all = total[0] + total[1] + total[2];
    const uint32_t need = tpp_link_handover_memory_size(SLOTS, sizeof(record));
    test_check(need != 0u && need <= sizeof memory,
               "handover memory size fits the test's memory (bytes)", need);
    test_check(tpp_link_handover_init(&queue, memory, sizeof memory, SLOTS,
                                      sizeof(record)) == TPP_LINK_OK,
               "handover init: OK", 0u);
    /* Task 0 is above this task, task 1 below it: task 1 is preempted in the middle of a
     * put by task 0, the interrupt and this task. */
    (void)xTaskCreateStatic(producer_main, "prod0", 256, (void *)(uintptr_t)0u, 3,
                            stack[0], &tcb[0]);
    (void)xTaskCreateStatic(producer_main, "prod1", 256, (void *)(uintptr_t)1u, 1,
                            stack[1], &tcb[1]);
    board_timer_start(1u, 1, hook_producer);
    const uint64_t deadline = tpp_os_now_ms() + 5000u;
    while (got < all) {
        record r = {0u, 0u};
        uint32_t len = 99u;
        if (tpp_link_handover_get(&queue, &r, sizeof r, &len) != TPP_LINK_OK) {
            break;
        }
        if (len == sizeof r) { /* the record of a producer: the next of its own sequence,
                                  so each one once and in order */
            bad += (r.producer < PRODUCERS && r.seq == expect[r.producer]) ? 0u : 1u;
            expect[r.producer < PRODUCERS ? r.producer : 0u]++;
            got++;
        } else if (tpp_os_now_ms() >= deadline) {
            break;
        } else {
            sleeps += (uint32_t)(tpp_os_signal_wait(&test_sig, deadline) ==
                                 1); /* empty: sleep until a producer wakes this task */
        }
    }
    board_timer_stop();
    uint32_t len = 99u;
    record r;
    test_check(got == all, "every record arrived (count)", got);
    test_check(bad == 0u, "each once and in the order of its producer (violations)", bad);
    test_check(expect[0] == total[0] && expect[1] == total[1] && expect[2] == total[2],
               "records per producer: task 0, task 1, interrupt", expect[2]);
    test_check(
        tpp_link_handover_get(&queue, &r, sizeof r, &len) == TPP_LINK_OK && len == 0u,
        "the queue is empty at the end", len);
    test_check(sleeps > 0u, "the consumer slept on the signal between records (sleeps)",
               sleeps);
    test_check(full_hits > 0u,
               "the queue was full at times: WOULD_BLOCK was met (puts refused)",
               full_hits);
}
