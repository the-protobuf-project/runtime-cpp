// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/boards/esp32s3/board_config.h
 * The settings of the board esp32s3 as the C sources read them: the CONFIG_TPP_LINK_*
 * symbols of tpp_link/Kconfig. Under ESP-IDF's own CMake the Kconfig of the component
 * fills sdkconfig.h and nothing here changes it. Under PlatformIO the Kconfig of a
 * library is not read, so its build script defines TPP_LINK_NO_KCONFIG and this header
 * gives each symbol the default of the Kconfig file; a build flag such as
 * -DCONFIG_TPP_LINK_UART2=1 or -DCONFIG_TPP_LINK_UART1=0 comes first. Test a switch with
 * \#if (an undefined symbol is 0), never with \#ifdef.
 * @ingroup link_boards */
#ifndef TPP_LINK_PLATFORMS_BOARDS_ESP32S3_BOARD_CONFIG_H_
#define TPP_LINK_PLATFORMS_BOARDS_ESP32S3_BOARD_CONFIG_H_

#include "sdkconfig.h"

#ifdef TPP_LINK_NO_KCONFIG
#if defined(CONFIG_BT_ENABLED) && !defined(CONFIG_TPP_LINK_ENTROPY_BT)
/** A Bluetooth controller that is enabled counts as an entropy source (only where
 * Bluetooth is built). */
#define CONFIG_TPP_LINK_ENTROPY_BT 1
#endif
#ifndef CONFIG_TPP_LINK_UART1
/** UART1 is in the board table. */
#define CONFIG_TPP_LINK_UART1 1
#endif
#ifndef CONFIG_TPP_LINK_UART0_TX
/** UART0 TX pin. */
#define CONFIG_TPP_LINK_UART0_TX 43
#endif
#ifndef CONFIG_TPP_LINK_UART0_RX
/** UART0 RX pin. */
#define CONFIG_TPP_LINK_UART0_RX 44
#endif
#ifndef CONFIG_TPP_LINK_UART0_BAUD
/** UART0 baud rate. */
#define CONFIG_TPP_LINK_UART0_BAUD 115200
#endif
#ifndef CONFIG_TPP_LINK_UART1_TX
/** UART1 TX pin. */
#define CONFIG_TPP_LINK_UART1_TX 17
#endif
#ifndef CONFIG_TPP_LINK_UART1_RX
/** UART1 RX pin. */
#define CONFIG_TPP_LINK_UART1_RX 18
#endif
#ifndef CONFIG_TPP_LINK_UART1_BAUD
/** UART1 baud rate. */
#define CONFIG_TPP_LINK_UART1_BAUD 115200
#endif
#ifndef CONFIG_TPP_LINK_UART2_TX
/** UART2 TX pin. */
#define CONFIG_TPP_LINK_UART2_TX 15
#endif
#ifndef CONFIG_TPP_LINK_UART2_RX
/** UART2 RX pin. */
#define CONFIG_TPP_LINK_UART2_RX 16
#endif
#ifndef CONFIG_TPP_LINK_UART2_BAUD
/** UART2 baud rate. */
#define CONFIG_TPP_LINK_UART2_BAUD 115200
#endif
#ifndef CONFIG_TPP_LINK_UART_RX_BUFFER
/** RX ring buffer of a UART that Link opens, in bytes. */
#define CONFIG_TPP_LINK_UART_RX_BUFFER 1024
#endif
#ifndef CONFIG_TPP_LINK_UART_TX_BUFFER
/** TX ring buffer of a UART that Link opens, in bytes. */
#define CONFIG_TPP_LINK_UART_TX_BUFFER 1024
#endif
#ifndef CONFIG_TPP_LINK_UART_EVENTS
/** Event queue depth of a UART that Link opens. */
#define CONFIG_TPP_LINK_UART_EVENTS 16
#endif
#ifndef CONFIG_TPP_LINK_UART_POLL_MS
/** Milliseconds between looks at the RX buffer of an adopted UART. */
#define CONFIG_TPP_LINK_UART_POLL_MS 5
#endif
#endif /* TPP_LINK_NO_KCONFIG */

#endif /* TPP_LINK_PLATFORMS_BOARDS_ESP32S3_BOARD_CONFIG_H_ */
