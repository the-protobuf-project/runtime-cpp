// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/platforms/os/freertos/qemu/test_main.c The QEMU test of the FreeRTOS OS port: the tasks, the check and the end of the run. The tests are in test_os.c, test_clock.c, test_handover.c. @ingroup link_os */
#include <stddef.h>

#include "FreeRTOS.h"
#include "board.h"
#include "task.h"
#include "test.h"
#include "tpp/link/codes.h"

tpp_os_signal test_sig;

static uint32_t checks;                    ///< The checks made so far.
static uint32_t failures;                  ///< The checks that failed so far.
static StaticTask_t main_tcb;              ///< The control block of the main test task.
static StaticTask_t helper_tcb;            ///< The control block of the helper task.
static StackType_t main_stack[512];        ///< The stack of the main test task.
static StackType_t helper_stack[256];      ///< The stack of the helper task.
static TaskHandle_t helper;                ///< The helper task, which test_helper_run notifies.
static void (*volatile helper_job)(void);  ///< The job that the helper task runs next.

void test_check(int ok, const char *name, uint64_t value) {
    checks++;
    failures += ok ? 0u : 1u;
    board_puts(ok ? "ok   " : "FAIL ");
    board_puts(name);
    board_puts(" = ");
    if ((value >> 63) != 0u) { /* a negative status of the core */
        board_puts("-");
        value = 0u - value;
    }
    board_put_u64(value);
    board_puts("\n");
}

void test_helper_run(void (*job)(void)) {
    helper_job = job;
    (void)xTaskNotifyGive(helper);
}

/** The helper task: sleeps until test_helper_run, runs the job, sleeps again. @param arg not used */
static void helper_main(void *arg) {
    (void)arg;
    for (;;) {
        (void)ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        helper_job();
    }
}

/** The main test task: owns test_sig, runs every part and ends the run with the number of failures as status. @param arg not used */
static void main_test(void *arg) {
    (void)arg;
    board_puts("start tick=");
    board_put_u64((uint64_t)xTaskGetTickCount());
    board_puts("\n");
    test_check(tpp_os_signal_init(&test_sig) == TPP_LINK_OK, "init in a task: OK", 0u);
    test_clock();
    test_tickless();
    test_os();
    test_wake();
#ifdef TPP_TEST_HANDOVER
    test_handover();
#else
    board_puts("skip handover: link/drivers/shared/handover.c is missing\n");
#endif
    tpp_os_signal_deinit(&test_sig);
    board_puts(failures == 0u ? "RESULT PASS checks=" : "RESULT FAIL checks=");
    board_put_u64(checks);
    board_puts(" failures=");
    board_put_u64(failures);
    board_puts("\n");
    board_exit(failures == 0u ? 0 : 1);
}

/** Checks that init refuses before the scheduler, makes the two tasks and starts the scheduler, which never returns. @return never: the run ends with board_exit */
int main(void) {
    tpp_os_signal early;
    board_init();
    /* Before the scheduler there is no task to wait: init says IO. */
    const int32_t early_rc = tpp_os_signal_init(&early);
    (void)xTaskCreateStatic(main_test, "main", 512, NULL, 2, main_stack, &main_tcb);
    helper = xTaskCreateStatic(helper_main, "helper", 256, NULL, 3, helper_stack, &helper_tcb);
    test_check(early_rc == TPP_LINK_E_IO, "init before the scheduler: IO", (uint64_t)early_rc);
    vTaskStartScheduler();
    board_exit(5);
}
