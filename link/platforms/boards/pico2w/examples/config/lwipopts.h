// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/platforms/boards/pico2w/examples/config/lwipopts.h
 * The lwIP options of the UDP build test of the board pico2w: lwIP with the sockets API
 * in its own task (NO_SYS 0), IPv4 and UDP over the CYW43439 (DHCP for the address), the
 * options that the Link UDP driver needs (sockets, poll, receive timeouts) and a modest
 * memory. Licence: the Pico SDK's licence for the radio allows it on Pico W family boards
 * only; this file is only ours. COMPILES ONLY.
 * @ingroup link_boards */
#ifndef TPP_PICO2W_LWIPOPTS_H_
#define TPP_PICO2W_LWIPOPTS_H_

/** lwIP runs in its own task, over the FreeRTOS of the SDK (sys_arch of
 * pico_lwip_freertos). */
#define NO_SYS 0
/** Sockets. */
#define LWIP_SOCKET 1
/** The sockets API names with the prefix lwip_ only: stacks/sockets/lwip.h calls them. */
#define LWIP_COMPAT_SOCKETS 0
/** No POSIX names for close and fcntl. */
#define LWIP_POSIX_SOCKETS_IO_NAMES 0
/** poll on a socket (tpp_sock_poll). */
#define LWIP_SOCKET_POLL 1
/** The netconn API under the sockets. */
#define LWIP_NETCONN 1
/**
 * errno is the C library's (picolibc's is thread-local): the SDK passes
 * -DLWIP_PROVIDE_ERRNO=1, which would make lwIP declare a plain errno of its own, so that
 * the link fails with "TLS reference mismatches non-TLS reference".
 */
#undef LWIP_PROVIDE_ERRNO
/** lwIP includes the C library's <errno.h>. */
#define LWIP_ERRNO_STDINCLUDE 1
/** struct timeval is the C library's. */
#define LWIP_TIMEVAL_PRIVATE 0
/** The memory of lwIP comes from its own pool. */
#define MEM_LIBC_MALLOC 0
/** Aligned for the 32-bit CPU. */
#define MEM_ALIGNMENT 4
/** Bytes of the pool. */
#define MEM_SIZE 12000
/** Packet buffers. */
#define PBUF_POOL_SIZE 16
/** UDP protocol control blocks. */
#define MEMP_NUM_UDP_PCB 4
/** TCP is not used by Link; the DHCP needs UDP only. */
#define LWIP_TCP 0
/** UDP. */
#define LWIP_UDP 1
/** IPv4 only. */
#define LWIP_IPV4 1
/** The address from DHCP. */
#define LWIP_DHCP 1
/** ARP. */
#define LWIP_ARP 1
/** Ethernet frames of the radio. */
#define LWIP_ETHERNET 1
/** Replies to ping. */
#define LWIP_ICMP 1
/** DNS is not used. */
#define LWIP_DNS 0
/** Callbacks on a change of the interface's state. */
#define LWIP_NETIF_STATUS_CALLBACK 1
/** The link callback. */
#define LWIP_NETIF_LINK_CALLBACK 1
/** The host name. */
#define LWIP_NETIF_HOSTNAME 1
/** The interface's name is set by the SDK. */
#define LWIP_NETIF_TX_SINGLE_PBUF 1
/** The core's own lock: the sockets API takes it. */
#define LWIP_TCPIP_CORE_LOCKING 1
/** Words of the stack of the tcpip task. */
#define TCPIP_THREAD_STACKSIZE 2048
/** The priority of the tcpip task. */
#define TCPIP_THREAD_PRIO 5
/** The mailbox of the tcpip task. */
#define TCPIP_MBOX_SIZE 16
/** The mailbox of a UDP socket. */
#define DEFAULT_UDP_RECVMBOX_SIZE 8
/** The mailbox of a raw socket. */
#define DEFAULT_RAW_RECVMBOX_SIZE 8
/** The mailbox of an accepting socket (unused). */
#define DEFAULT_ACCEPTMBOX_SIZE 4
/** Receive timeouts on sockets. */
#define LWIP_SO_RCVTIMEO 1

#endif /* TPP_PICO2W_LWIPOPTS_H_ */
