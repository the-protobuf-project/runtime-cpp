// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0
/** @file link/platforms/os/freertos/qemu/board.c The machine mps2-an385: UART0 (CMSDK), timer 0 (CMSDK, interrupt 8), the NVIC and semihosting. See board.h. @ingroup link_os */
#include "board.h"

#include "FreeRTOS.h"
#include "task.h"

#define REG(addr) (*(volatile uint32_t *)(uintptr_t)(addr))  ///< The 32-bit register at addr.
#define UART_DATA 0x40004000u                                ///< The data register of UART0.
#define UART_CTRL 0x40004008u                                ///< The control register of UART0.
#define UART_BAUDDIV 0x40004010u                             ///< The baud divider of UART0.
#define TIMER_CTRL 0x40000000u                               ///< The control register of timer 0.
#define TIMER_RELOAD 0x40000008u                             ///< The reload value of timer 0.
#define TIMER_INTCLEAR 0x4000000Cu                           ///< The register that acknowledges the interrupt of timer 0.
#define TIMER1_CTRL 0x40001000u                              ///< The control register of timer 1.
#define TIMER1_VALUE 0x40001004u                             ///< The current value of timer 1, which counts down.
#define TIMER1_RELOAD 0x40001008u                            ///< The reload value of timer 1.
#define TIMER_IRQ 8u                                         ///< The interrupt number of timer 0.
#define NVIC_ISER0 0xE000E100u                               ///< The first interrupt set-enable register of the NVIC.
#define NVIC_IPR 0xE000E400u                                 ///< The interrupt priority registers of the NVIC, one byte per interrupt.
#define TICKS_PER_MS (configCPU_CLOCK_HZ / 1000u)            ///< The counts of a timer in one millisecond.

static volatile board_isr_fn timer_hook;  ///< What the interrupt of timer 0 runs, or NULL.
static volatile int timer_periodic;       ///< Non-zero when timer 0 runs every period, 0 for one shot.

void board_init(void) {
    REG(UART_BAUDDIV) = 16u;
    REG(UART_CTRL) = 1u;                                                                              /* transmit enable */
    *(volatile uint8_t *)(uintptr_t)(NVIC_IPR + TIMER_IRQ) = (uint8_t)(5u << (8u - configPRIO_BITS)); /* below configMAX_SYSCALL_INTERRUPT_PRIORITY */
    REG(NVIC_ISER0) = 1u << TIMER_IRQ;
}

void board_puts(const char *s) {
    while (*s != '\0') {
        REG(UART_DATA) = (uint32_t)(uint8_t)*s++;
    }
}

void board_put_u64(uint64_t v) {
    char buf[21];
    unsigned i = sizeof buf;
    buf[--i] = '\0';
    do {
        buf[--i] = (char)('0' + (unsigned)(v % 10u));
        v /= 10u;
    } while (v != 0u);
    board_puts(&buf[i]);
}

void board_exit(int status) {
    const uint32_t block[2] = {0x20026u, (uint32_t)status}; /* ADP_Stopped_ApplicationExit and the exit status of QEMU */
    register uint32_t op __asm__("r0") = 0x20u;             /* SYS_EXIT_EXTENDED */
    register const uint32_t *arg __asm__("r1") = block;
    for (;;) {
        __asm__ volatile("bkpt 0xAB" : "+r"(op) : "r"(arg) : "memory");
    }
}

void board_timer_start(uint32_t ms, int periodic, board_isr_fn hook) {
    REG(TIMER_CTRL) = 0u;
    timer_hook = hook;
    timer_periodic = periodic;
    REG(TIMER_RELOAD) = ms * TICKS_PER_MS; /* writing the reload value sets the counter too */
    REG(TIMER_CTRL) = 1u | 8u;             /* enable, interrupt enable */
}

void board_timer_stop(void) {
    REG(TIMER_CTRL) = 0u;
}

void board_counter_start(void) {
    REG(TIMER1_CTRL) = 0u;
    REG(TIMER1_RELOAD) = 0xFFFFFFFFu; /* counts down from here; writing the reload value sets the counter too */
    REG(TIMER1_CTRL) = 1u;            /* enable, no interrupt */
}

uint32_t board_counter_ticks(void) {
    return 0xFFFFFFFFu - REG(TIMER1_VALUE);
}

/** Timer 0 interrupt: acknowledge, stop when it is a one-shot, run the hook. */
void Timer0_Handler(void) {
    REG(TIMER_INTCLEAR) = 1u;
    if (!timer_periodic) {
        board_timer_stop();
    }
    if (timer_hook != NULL) {
        timer_hook();
    }
}

void tpp_test_assert_failed(const char *file, int line) {
    board_puts("FAIL kernel assert ");
    board_puts(file);
    board_puts(":");
    board_put_u64((uint64_t)line);
    board_puts("\n");
    board_exit(97);
}

/** Called by FreeRTOS when a task overflows its stack: prints the name of the task and ends the run as a failure. @param task the task (not used) @param name its name */
void vApplicationStackOverflowHook(TaskHandle_t task, char *name) {
    (void)task;
    board_puts("FAIL stack overflow in ");
    board_puts(name);
    board_puts("\n");
    board_exit(96);
}
