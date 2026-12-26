// The command line of the UDP mode of the peer (docs/interop.md section 5).
#ifndef TPP_HOST_INTEROP_UDP_ARGS_H_
#define TPP_HOST_INTEROP_UDP_ARGS_H_

#include <cstdint>

#include "host/interop/peer_link.h"
#include "host/soak/profile.h"

namespace tpp_interop {

/// What "peer --udp ..." was given.
struct UdpArgs {
  /// The ports: the one this peer binds, the one of the other peer.
  std::uint32_t local = 0, peer = 0;
  /// 0 = A, 1 = B.
  std::uint32_t role = 0;
  /// The seed, and the number of messages of the whole schedule (both roles together).
  std::uint64_t seed = 1;
  /// Messages of the schedule.
  std::uint32_t messages = 0;
  /// Unit size; 0 = by seed, as in the soak.
  std::uint32_t mtu = 0;
  /// The bad link of the sending direction; null = none (a plain UDP socket).
  const tpp_soak::Profile* profile = nullptr;
  /// A restarted peer: the schedule time already gone, the items of each channel already taken, and the next counter of each of its six
  /// streams (index = stream key minus 6 * role).
  std::uint64_t offset_ms = 0;
  /// Items already taken per channel.
  std::uint32_t skip[3] = {};
  /// Next counters of the six streams.
  std::uint32_t counters[6] = {};
  /// The fault to inject.
  Fault fault = Fault::kNone;
};

/// Parses argv (which holds --udp LOCAL PEER and the options); false with a message on stderr.
bool ParseUdpArgs(int argc, char** argv, UdpArgs* a);

}  // namespace tpp_interop

#endif  // TPP_HOST_INTEROP_UDP_ARGS_H_
