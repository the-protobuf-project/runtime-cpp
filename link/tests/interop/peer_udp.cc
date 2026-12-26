// The command line of the real-time mode of the peer; see peer_udp.h.
#include "link/tests/interop/peer_udp.h"

#include <cstdio>
#include <cstring>

#include "link/tests/interop/lp.h"
#include "link/tests/interop/rt_peer.h"

namespace tpp_interop {
namespace {
/// Parses argv: [--fault F] --udp LOCAL PEER [--bad PROFILE], each at most once and in this order, ports 1..65535 (Q220); false when it does
/// not fit. --fault is a test hook of this peer (the orchestrator adds its words after the command line it was given).
bool ParseArgs(int argc, char** argv, RtArgs* a) {
  int i = 1;
  if (i + 1 < argc && std::strcmp(argv[i], "--fault") == 0) {
    const char* v = argv[i + 1];
    if (std::strcmp(v, "dup-delivery") != 0 && std::strcmp(v, "drop-done") != 0) return false;
    a->fault = std::strcmp(v, "dup-delivery") == 0 ? Fault::kDupDelivery : Fault::kDropDone;
    i += 2;
  }
  std::uint64_t l = 0, p = 0;
  if (argc - i < 3 || std::strcmp(argv[i], "--udp") != 0) return false;
  if (!ParseU64(argv[i + 1], &l) || !ParseU64(argv[i + 2], &p) || l < 1U || l > 65535U || p < 1U || p > 65535U) return false;
  a->local = static_cast<std::uint32_t>(l);
  a->peer = static_cast<std::uint32_t>(p);
  i += 3;
  if (i == argc) return true;
  if (argc - i != 2 || std::strcmp(argv[i], "--bad") != 0) return false;
  a->bad = tpp_soak::FindProfile(argv[i + 1]);
  return a->bad != nullptr;
}
}  // namespace

int RunUdpPeer(int argc, char** argv) {
  RtArgs a;
  if (!ParseArgs(argc, argv, &a)) {
    std::fprintf(stderr, "usage: peer [--fault dup-delivery|drop-done] --udp LOCAL_PORT PEER_PORT [--bad mild|harsh|reorder-heavy]\n");
    return 2;
  }
  RtPeer peer(a);
  return peer.Run();
}

}  // namespace tpp_interop
