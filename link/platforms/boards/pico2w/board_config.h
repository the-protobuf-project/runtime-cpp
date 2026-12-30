// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/boards/pico2w/board_config.h
 * The settings of the board pico2w as board.c and the UART port read them: plain macros
 * with the defaults below, each changed by a compile definition
 * (target_compile_definitions(tpp_link PUBLIC TPP_PICO2W_UART0=1), or -D on the command
 * line). Test a switch with \#if, never with \#ifdef. The pins are the SDK's: uart0 can
 * use GP0/GP1, GP12/GP13 or GP16/GP17, uart1 GP4/GP5 or GP8/GP9 (RP2350A); pin choices
 * are not checked here.
 * @ingroup link_boards */
#ifndef TPP_LINK_PLATFORMS_BOARDS_PICO2W_BOARD_CONFIG_H_
#define TPP_LINK_PLATFORMS_BOARDS_PICO2W_BOARD_CONFIG_H_

#ifndef TPP_PICO2W_UART0
/** 1: list uart0 in tpp_board_uarts (the SDK's console UART by default: only if stdio
 * goes elsewhere). */
#define TPP_PICO2W_UART0 0
#endif
#ifndef TPP_PICO2W_UART0_TX
/** UART0 TX pin (GPIO). */
#define TPP_PICO2W_UART0_TX 0
#endif
#ifndef TPP_PICO2W_UART0_RX
/** UART0 RX pin (GPIO). */
#define TPP_PICO2W_UART0_RX 1
#endif
#ifndef TPP_PICO2W_UART0_BAUD
/** UART0 baud rate. */
#define TPP_PICO2W_UART0_BAUD 115200
#endif
#ifndef TPP_PICO2W_UART1
/** 1: list uart1 in tpp_board_uarts. */
#define TPP_PICO2W_UART1 1
#endif
#ifndef TPP_PICO2W_UART1_TX
/** UART1 TX pin (GPIO). */
#define TPP_PICO2W_UART1_TX 4
#endif
#ifndef TPP_PICO2W_UART1_RX
/** UART1 RX pin (GPIO). */
#define TPP_PICO2W_UART1_RX 5
#endif
#ifndef TPP_PICO2W_UART1_BAUD
/** UART1 baud rate. */
#define TPP_PICO2W_UART1_BAUD 115200
#endif

#endif /* TPP_LINK_PLATFORMS_BOARDS_PICO2W_BOARD_CONFIG_H_ */
