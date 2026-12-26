// The peer binary: "linkpeer 1" over stdin and stdout, or with --udp the real-time profile over a UDP socket (peer_udp.h).
#include <cstdio>
#include <cstring>
#include <iostream>
#include <string>

#include "link/tests/interop/lp.h"
#include "link/tests/interop/peer_cmd.h"
#include "link/tests/interop/peer_udp.h"

namespace {
/// The fault named on the command line, or kNone.
tpp_interop::Fault FaultOf(const char* name) {
  if (std::strcmp(name, "dup-delivery") == 0) return tpp_interop::Fault::kDupDelivery;
  if (std::strcmp(name, "drop-done") == 0) return tpp_interop::Fault::kDropDone;
  return tpp_interop::Fault::kNone;
}
}  // namespace

int main(int argc, char** argv) {
  for (int i = 1; i < argc; ++i) {
    if (std::strcmp(argv[i], "--udp") == 0) return tpp_interop::RunUdpPeer(argc, argv);
  }
  tpp_interop::Fault fault = tpp_interop::Fault::kNone;
  for (int i = 1; i < argc; ++i) {
    if (std::strcmp(argv[i], "--fault") == 0 && i + 1 < argc && FaultOf(argv[i + 1]) != tpp_interop::Fault::kNone) {
      fault = FaultOf(argv[++i]);
    } else {
      std::fprintf(stderr, "usage: peer [--fault dup-delivery|drop-done] | peer [--fault F] --udp LOCAL_PORT PEER_PORT [--bad PROFILE]\n");
      return 2;
    }
  }
  tpp_interop::Peer peer(fault);
  std::printf("%s\n", tpp_interop::kBanner);
  std::fflush(stdout);
  std::string line;
  while (!peer.quit() && std::getline(std::cin, line)) {
    const std::string answer = peer.Handle(line);
    std::fwrite(answer.data(), 1, answer.size(), stdout);
    std::fflush(stdout);
  }
  return 0;
}
