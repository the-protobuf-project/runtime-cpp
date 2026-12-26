// The command line of the real-time mode of the peer; see peer_udp.h.
#include "host/interop/peer_udp.h"

#include <cstdio>
#include <cstring>

#include "host/interop/lp.h"
#include "host/interop/rt_peer.h"

namespace tpp_interop {
namespace {
/// Parses argv (--udp LOCAL PEER, --bad PROFILE, --fault F); false when it does not fit.
bool ParseArgs(int argc, char** argv, RtArgs* a) {
  bool ports = false;
  for (int i = 1; i < argc; ++i) {
    const char* w = argv[i];
    const char* v = i + 1 < argc ? argv[i + 1] : "";
    std::uint64_t l = 0, p = 0;
    if (std::strcmp(w, "--udp") == 0 && i + 2 < argc) {
      if (!ParseU64(argv[i + 1], &l) || !ParseU64(argv[i + 2], &p) || l < 1U || l > 65535U || p < 1U || p > 65535U) return false;
      a->local = static_cast<std::uint32_t>(l);
      a->peer = static_cast<std::uint32_t>(p);
      ports = true;
      i += 2;
    } else if (std::strcmp(w, "--bad") == 0 && tpp_soak::FindProfile(v) != nullptr) {
      a->bad = tpp_soak::FindProfile(v);
      ++i;
    } else if (std::strcmp(w, "--fault") == 0 && (std::strcmp(v, "dup-delivery") == 0 || std::strcmp(v, "drop-done") == 0)) {
      a->fault = std::strcmp(v, "dup-delivery") == 0 ? Fault::kDupDelivery : Fault::kDropDone;
      ++i;
    } else {
      return false;
    }
  }
  return ports;
}
}  // namespace

int RunUdpPeer(int argc, char** argv) {
  RtArgs a;
  if (!ParseArgs(argc, argv, &a)) {
    std::fprintf(stderr, "usage: peer --udp LOCAL_PORT PEER_PORT [--bad mild|harsh|reorder-heavy] [--fault dup-delivery|drop-done]\n");
    return 2;
  }
  RtPeer peer(a);
  return peer.Run();
}

}  // namespace tpp_interop
