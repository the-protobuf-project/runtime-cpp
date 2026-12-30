// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/interop/peer/rt/peer_udp.h The real-time mode of the peer: "peer
 * [--fault F] [--key HEX64 [--key-id N]] --udp LOCAL_PORT PEER_PORT [--bad PROFILE]"
 * (docs/interop.md section 6), or with the units as CAN frames, one in each UDP datagram
 * (the CAN binding over the test-only frame port): "... --can-udp LOCAL_PORT PEER_PORT
 * [--fd]" (the README of this folder, "CAN frames"). @ingroup link_tests */
#ifndef TPP_HOST_INTEROP_PEER_UDP_H_
#define TPP_HOST_INTEROP_PEER_UDP_H_

namespace tpp_interop {

/// Runs the real-time profile of linkpeer 1 with the command line of main: a link over a
/// UDP socket on 127.0.0.1, commands on stdin, event lines on stdout at the moment they
/// happen. Returns the exit code (0 ended by quit or the end of stdin, 2 bad command
/// line).
int RunUdpPeer(int argc, char* const* argv);

}  // namespace tpp_interop

#endif  // TPP_HOST_INTEROP_PEER_UDP_H_
