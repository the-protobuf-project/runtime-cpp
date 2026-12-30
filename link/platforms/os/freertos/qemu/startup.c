// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/os/freertos/qemu/startup.c Start-up of the QEMU test (Cortex-M3):
 * the vector table, the reset handler and the handlers of faults. @ingroup link_os */
#include <stdint.h>

#include "board.h"

extern uint32_t _estack;  ///< The top of the stack (link.ld).
extern uint32_t _sidata;  ///< Where the initial values of .data are in flash (link.ld).
extern uint32_t _sdata;   ///< The start of .data in RAM (link.ld).
extern uint32_t _edata;   ///< The end of .data in RAM (link.ld).
extern uint32_t _sbss;    ///< The start of .bss (link.ld).
extern uint32_t _ebss;    ///< The end of .bss (link.ld).
/** The test (test_main.c). @return its status, which is not used */
extern int main(void);

/** The reset handler: copies .data, zeroes .bss, runs main and ends the run if it
 * returns. */
void Reset_Handler(void);
/** An interrupt or exception that nobody expects fails the run, with the address of the
 * fault registers. */
void Default_Handler(void);
/// The NMI: Default_Handler.
void NMI_Handler(void) __attribute__((weak, alias("Default_Handler")));
/// A hard fault: Default_Handler.
void HardFault_Handler(void) __attribute__((weak, alias("Default_Handler")));
/// A memory management fault: Default_Handler.
void MemManage_Handler(void) __attribute__((weak, alias("Default_Handler")));
/// A bus fault: Default_Handler.
void BusFault_Handler(void) __attribute__((weak, alias("Default_Handler")));
/// A usage fault: Default_Handler.
void UsageFault_Handler(void) __attribute__((weak, alias("Default_Handler")));
/// The debug monitor: Default_Handler.
void DebugMon_Handler(void) __attribute__((weak, alias("Default_Handler")));
void SVC_Handler(void);      ///< The SVC handler of the FreeRTOS port.
void PendSV_Handler(void);   ///< The PendSV handler of the FreeRTOS port.
void SysTick_Handler(void);  ///< The SysTick handler of the FreeRTOS port.
void Timer0_Handler(void);   ///< The interrupt of timer 0 (board.c).

/** The vector table at address 0: the stack, the system handlers, then the interrupts of
 * the machine (the first: UART0 transmit). */
__attribute__((section(".isr_vector"), used)) static const uintptr_t vectors[16 + 32] = {
    (uintptr_t)&_estack,
    (uintptr_t)Reset_Handler,
    (uintptr_t)NMI_Handler,
    (uintptr_t)HardFault_Handler,
    (uintptr_t)MemManage_Handler,
    (uintptr_t)BusFault_Handler,
    (uintptr_t)UsageFault_Handler,
    0u,
    0u,
    0u,
    0u,
    (uintptr_t)SVC_Handler,
    (uintptr_t)DebugMon_Handler,
    0u,
    (uintptr_t)PendSV_Handler,
    (uintptr_t)SysTick_Handler,
    [16 + 8] =
        (uintptr_t)Timer0_Handler, /* the timer of the test: interrupt 8 of the machine */
    [16 + 31] = (uintptr_t)Default_Handler,
};

void Reset_Handler(void) {
    for (uint32_t *dst = &_sdata, *src = &_sidata; dst < &_edata;) {
        *dst++ = *src++;
    }
    for (uint32_t *p = &_sbss; p < &_ebss; p++) {
        *p = 0u;
    }
    (void)main();
    board_exit(3);
}

/* An interrupt or exception that nobody expects fails the run, with the address of the
 * fault registers. */
void Default_Handler(void) {
    board_puts("FAIL unexpected exception, ICSR=");
    board_put_u64(*(volatile uint32_t *)0xE000ED04u & 0x1FFu);
    board_puts(" CFSR=");
    board_put_u64(*(volatile uint32_t *)0xE000ED28u);
    board_puts("\n");
    board_exit(98);
}
