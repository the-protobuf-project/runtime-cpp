// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/os/zephyr/qemu/src/main.c The QEMU test of the Zephyr OS port:
 * the main thread, the helper thread, the check, the watchdog and the end of the run. The
 * cases are in test_clock.c, test_os.c and test_handover.c. @ingroup link_os */
#include <stdint.h>

#include <zephyr/kernel.h>
#include <zephyr/sys/printk.h>

#include "test.h"
#include "tpp/link/codes.h"

#define WATCHDOG_MS \
    20000  ///< virtual time: a run that is stuck (a lost wake) ends here, with its own
           ///< status

tpp_os_signal test_sig;

static uint32_t checks;                ///< The checks made so far.
static uint32_t failures;              ///< The checks that failed so far.
static struct k_thread helper_thread;  ///< The helper thread.
/* The stack of the helper thread, and the semaphore that test_helper_run gives to start
 * the helper's job. Hidden from Doxygen, which reads the Zephyr macros as functions. */
/// @cond
static K_THREAD_STACK_DEFINE(helper_stack, 1024);
static K_SEM_DEFINE(helper_go, 0, 1);
/// @endcond
static void (*volatile helper_job)(void);  ///< The job that the helper thread runs next.
static struct k_timer watchdog;            ///< The timer that ends a stuck run.

void test_check(int ok, const char *name, uint64_t value) {
    checks++;
    failures += ok ? 0u : 1u;
    if ((value >> 63) != 0u) { /* a negative status of the core */
        printk("%s%s = -%u\n", ok ? "ok   " : "FAIL ", name,
               (unsigned)(0u - (uint32_t)value));
    } else {
        printk("%s%s = %u\n", ok ? "ok   " : "FAIL ", name, (unsigned)value);
    }
}

void test_exit(int status) {
    const uint32_t block[2] = {
        0x20026u,
        (uint32_t)status}; /* ADP_Stopped_ApplicationExit and the exit status of QEMU */
    register uint32_t op __asm__("r0") = 0x20u; /* SYS_EXIT_EXTENDED */
    register const uint32_t *arg __asm__("r1") = block;
    for (;;) {
        __asm__ volatile("bkpt 0xAB" : "+r"(op) : "r"(arg) : "memory");
    }
}

uint64_t test_slack_ms(void) {
    return (1000u + CONFIG_SYS_CLOCK_TICKS_PER_SEC - 1u) /
               CONFIG_SYS_CLOCK_TICKS_PER_SEC +
           1u;
}

void test_helper_run(void (*job)(void)) {
    helper_job = job;
    k_sem_give(&helper_go);
}

/** The helper thread: sleeps until test_helper_run, runs the job, sleeps again. @param a
 * not used @param b not used @param c not used */
static void helper_main(void *a, void *b, void *c) {
    (void)a;
    (void)b;
    (void)c;
    for (;;) {
        (void)k_sem_take(&helper_go, K_FOREVER);
        helper_job();
    }
}

/** The watchdog timer of the run: a wake that never came ends the run with 98.
 * @param timer the watchdog (not used) */
static void watchdog_fired(struct k_timer *timer) {
    (void)timer;
    printk("FAIL watchdog: the run is stuck (a wake that never came)\n");
    test_exit(98);
}

/** A failed kernel assertion ends the run (CONFIG_ASSERT: a wait in an interrupt, say).
 * @param file the source file of the assertion @param line its line */
void assert_post_action(const char *file, unsigned int line) {
    printk("FAIL kernel assert %s:%u\n", file, line);
    test_exit(97);
}

/** Starts the helper thread and the watchdog, runs every part and ends the run with the
 * number of failures as status. @return never: the run ends with test_exit */
int main(void) {
    printk("start ticks/s=%d uptime=%u\n", CONFIG_SYS_CLOCK_TICKS_PER_SEC,
           (unsigned)k_uptime_get());
    k_thread_priority_set(k_current_get(), 5);
    (void)k_thread_create(&helper_thread, helper_stack,
                          K_THREAD_STACK_SIZEOF(helper_stack), helper_main, NULL, NULL,
                          NULL, 3, 0, K_NO_WAIT);
    k_timer_init(&watchdog, watchdog_fired, NULL);
    k_timer_start(&watchdog, K_MSEC(WATCHDOG_MS), K_NO_WAIT);
    test_check(tpp_os_signal_init(&test_sig) == TPP_LINK_OK, "init in a thread: OK", 0u);
    test_clock();
    test_os();
    test_wake();
    test_handover();
    tpp_os_signal_deinit(&test_sig);
    printk("%s checks=%u failures=%u\n", failures == 0u ? "RESULT PASS" : "RESULT FAIL",
           (unsigned)checks, (unsigned)failures);
    test_exit(failures == 0u ? 0 : 1);
    return 0;
}
