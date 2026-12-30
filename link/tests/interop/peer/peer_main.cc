// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/interop/peer/peer_main.cc The peer binary: "linkpeer 1" over stdin
 * and stdout, or with --udp the real-time profile over a UDP socket (peer_udp.h).
 * Options: --fault dup-delivery|drop-done; --key HEX64 [--key-id N] [--wrong-key]: a
 * required side with that pre-shared key (the README of this folder, "Protected peers").
 * @ingroup link_tests */
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>

#include "link/tests/interop/peer/lp.h"
#include "link/tests/interop/peer/peer_cmd.h"
#include "link/tests/interop/peer/rt/peer_udp.h"

namespace {
/// The fault named on the command line, or kNone.
tpp_interop::Fault FaultOf(const char* name) {
  if (std::strcmp(name, "dup-delivery") == 0) {
    return tpp_interop::Fault::kDupDelivery;
  }
  if (std::strcmp(name, "drop-done") == 0) {
    return tpp_interop::Fault::kDropDone;
  }
  return tpp_interop::Fault::kNone;
}

/// What the options of a protected peer (--key, --key-id, --wrong-key) say; wrong flips
/// the first bit of the key, after all options are read.
struct SecOptions {
  tpp_interop::PeerSecurity sec;
  bool wrong = false;
};

/// Takes the option at argv[i] (and its value) when it is one of the protection options;
/// false when it is not or its value is bad.
bool SecOption(int argc, char* const* argv, int* i, SecOptions* o) {
  const char* a = argv[*i];
  if (std::strcmp(a, "--wrong-key") == 0) {
    return o->wrong = true;
  }
  if (*i + 1 >= argc) {
    return false;
  }
  const std::string v = argv[*i + 1];
  std::uint64_t id = 0;
  if (std::strcmp(a, "--key") == 0 && tpp_interop::ParseKey(v, &o->sec)) {
    o->sec.on = true;
  } else if (std::strcmp(a, "--key-id") == 0 && tpp_interop::ParseU64(v, &id) &&
             id <= 255U) {
    o->sec.key_id = static_cast<std::uint32_t>(id);
  } else {
    return false;
  }
  ++*i;
  return true;
}
}  // namespace

/// Runs the peer: the UDP profile with --udp or --can-udp, otherwise "linkpeer 1" over
/// stdin and stdout with the fault and key options. @return 0, or 2 for bad options
int main(int argc, char* const* argv) {
  for (int i = 1; i < argc; ++i) {
    if (std::strcmp(argv[i], "--udp") == 0 || std::strcmp(argv[i], "--can-udp") == 0) {
      return tpp_interop::RunUdpPeer(argc, argv);
    }
  }
  tpp_interop::Fault fault = tpp_interop::Fault::kNone;
  SecOptions so;
  for (int i = 1; i < argc; ++i) {
    if (std::strcmp(argv[i], "--fault") == 0 && i + 1 < argc &&
        FaultOf(argv[i + 1]) != tpp_interop::Fault::kNone) {
      fault = FaultOf(argv[++i]);
    } else if (!SecOption(argc, argv, &i, &so)) {
      std::fprintf(
          stderr,
          "usage: peer [--fault dup-delivery|drop-done] [--key HEX64 [--key-id N] "
          "[--wrong-key]] | peer [--fault F] --udp LOCAL_PORT PEER_PORT [--bad "
          "PROFILE]\n");
      return 2;
    }
  }
  so.sec.crypto = tpp_interop::ProviderCrypto();
  if (so.sec.on && so.sec.crypto == nullptr) {
    std::fprintf(stderr,
                 "peer: --key needs a build with the core option security and the host "
                 "test provider (Mbed TLS folder); this one has none\n");
    return 2;
  }
  if (so.wrong && !so.sec.on) {
    return std::fprintf(stderr, "peer: --wrong-key needs --key\n"), 2;
  }
  if (so.wrong) {
    so.sec.key[0] ^= 1U;
  }
  tpp_interop::Peer peer(fault);
  peer.SetSecurity(so.sec);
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
