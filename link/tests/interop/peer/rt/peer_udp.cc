// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/interop/peer/rt/peer_udp.cc The command line of the real-time mode of
 * the peer; see peer_udp.h. @ingroup link_tests */
#include "link/tests/interop/peer/rt/peer_udp.h"

#include <cstdio>
#include <cstring>

#include "link/tests/interop/peer/lp.h"
#include "link/tests/interop/peer/rt/rt_peer.h"

namespace tpp_interop {
namespace {
/// Parses the ports at argv[i], argv[i+1]: 1..65535 (Q220); false when they do not fit.
bool Ports(char* const* argv, int i, RtArgs* a) {
  std::uint64_t l = 0, p = 0;
  if (!ParseU64(argv[i], &l) || !ParseU64(argv[i + 1], &p) || l < 1U || l > 65535U ||
      p < 1U || p > 65535U) {
    return false;
  }
  a->local = static_cast<std::uint32_t>(l);
  a->peer = static_cast<std::uint32_t>(p);
  return true;
}

/// Parses argv: [--fault F] [--key HEX64 [--key-id N]] then --udp LOCAL PEER [--bad
/// PROFILE] or --can-udp LOCAL PEER [--fd], each at most once and in this order; false
/// when it does not fit. --fault is a test hook of this peer (the orchestrator adds its
/// words after the command line it was given); --key makes the link a required side.
bool ParseArgs(int argc, char* const* argv, RtArgs* a) {
  int i = 1;
  if (i + 1 < argc && std::strcmp(argv[i], "--fault") == 0) {
    const char* v = argv[i + 1];
    if (std::strcmp(v, "dup-delivery") != 0 && std::strcmp(v, "drop-done") != 0) {
      return false;
    }
    a->fault =
        std::strcmp(v, "dup-delivery") == 0 ? Fault::kDupDelivery : Fault::kDropDone;
    i += 2;
  }
  std::uint64_t id = 0;
  if (i + 1 < argc && std::strcmp(argv[i], "--key") == 0) {
    if (!ParseKey(argv[i + 1], &a->sec)) {
      return false;
    }
    a->sec.on = true;
    i += 2;
    if (i + 1 < argc && std::strcmp(argv[i], "--key-id") == 0) {
      if (!ParseU64(argv[i + 1], &id) || id > 255U) {
        return false;
      }
      a->sec.key_id = static_cast<std::uint32_t>(id);
      i += 2;
    }
  }
  if (argc - i < 3 ||
      (std::strcmp(argv[i], "--udp") != 0 && std::strcmp(argv[i], "--can-udp") != 0)) {
    return false;
  }
  a->can = std::strcmp(argv[i], "--can-udp") == 0;
  if (!Ports(argv, i + 1, a)) {
    return false;
  }
  i += 3;
  if (i == argc) {
    return true;
  }
  if (a->can) {
    a->fd = argc - i == 1 && std::strcmp(argv[i], "--fd") == 0;
    return a->fd;
  }
  if (argc - i != 2 || std::strcmp(argv[i], "--bad") != 0) {
    return false;
  }
  a->bad = tpp_soak::FindProfile(argv[i + 1]);
  return a->bad != nullptr;
}
}  // namespace

/// Runs the real-time peer from its command line. @return 0, or 2 for bad options or a
/// key without a crypto provider
int RunUdpPeer(int argc, char* const* argv) {
  RtArgs a;
  if (!ParseArgs(argc, argv, &a)) {
    std::fprintf(stderr,
                 "usage: peer [--fault dup-delivery|drop-done] [--key HEX64 [--key-id "
                 "N]] --udp LOCAL_PORT PEER_PORT [--bad mild|harsh|reorder-heavy] | ... "
                 "--can-udp LOCAL_PORT PEER_PORT [--fd]\n");
    return 2;
  }
  a.sec.crypto = ProviderCrypto();
  if (a.sec.on && a.sec.crypto == nullptr) {
    std::fprintf(stderr,
                 "peer: --key needs a build with the core option security and the host "
                 "test provider (Mbed TLS folder); this one has none\n");
    return 2;
  }
  RtPeer peer(a);
  return peer.Run();
}

}  // namespace tpp_interop
