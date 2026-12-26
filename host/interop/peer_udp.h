// The real-time mode of the peer: "peer --udp LOCAL_PORT PEER_PORT [--bad PROFILE] [--fault F]" (docs/interop.md section 6).
#ifndef TPP_HOST_INTEROP_PEER_UDP_H_
#define TPP_HOST_INTEROP_PEER_UDP_H_

namespace tpp_interop {

/// Runs the real-time profile of linkpeer 1 with the command line of main: a link over a UDP socket on 127.0.0.1, commands on stdin,
/// event lines on stdout at the moment they happen. Returns the exit code (0 ended by quit or the end of stdin, 2 bad command line).
int RunUdpPeer(int argc, char** argv);

}  // namespace tpp_interop

#endif  // TPP_HOST_INTEROP_PEER_UDP_H_
