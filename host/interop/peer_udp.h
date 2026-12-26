// The UDP mode of the peer: "peer --udp LOCAL_PORT PEER_PORT --role A|B --seed S --messages M [options]" (docs/interop.md section 5).
#ifndef TPP_HOST_INTEROP_PEER_UDP_H_
#define TPP_HOST_INTEROP_PEER_UDP_H_

namespace tpp_interop {

/// Runs the UDP mode with the command line of main: a link over a UDP socket on 127.0.0.1 (through the bad link of the profile), the seeded
/// traffic of this role against the wall clock, one line per start, delivery, completion and handler run on stdout; "quit" on stdin ends it.
/// Returns the exit code (0 ended by quit, 2 bad command line, 1 failure).
int RunUdpPeer(int argc, char** argv);

}  // namespace tpp_interop

#endif  // TPP_HOST_INTEROP_PEER_UDP_H_
