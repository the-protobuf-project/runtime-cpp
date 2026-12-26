// Setting up the UDP peer: link, socket, bad link and pump; see udp_peer.h.
#include <cstdio>

#include "host/interop/udp_peer.h"
#include "host/soak/rng.h"

namespace tpp_interop {

bool UdpPeer::Setup() {
  const LinkSetup s{a_.role, a_.mtu, TPP_LINK_T_BOUNDARIES, tpp_soak::kChannels + 1U, tpp_soak::kMaxMessage, 2, 3, 4, tpp_soak::kNames, a_.seed};
  for (std::uint32_t i = 0; i < 6U; ++i) counters_[i] = a_.counters[i];
  link_.fault = a_.fault;
  link_.on_request = &UdpPeer::OnRequest;
  if (link_.Init(s) != TPP_LINK_OK) return false;
  if (tpp_host_udp_open(&udp_, "127.0.0.1", static_cast<std::uint16_t>(a_.local), a_.mtu) != TPP_LINK_OK ||
      tpp_host_udp_connect(&udp_, "127.0.0.1", static_cast<std::uint16_t>(a_.peer)) != TPP_LINK_OK || tpp_host_udp_ops(&udp_, &inner_) != TPP_LINK_OK) {
    std::fprintf(stderr, "peer: cannot open the UDP socket on port %u\n", a_.local);
    return false;
  }
  slots_.assign(256, tpp_host_bad_slot{});
  data_.assign(256U * a_.mtu, 0U);
  tpp_host_bad_config bc = {};
  bc.inner = inner_;
  bc.direction = TPP_HOST_BAD_SEND;
  bc.seed = tpp_soak::Mix(a_.seed * 2U + a_.role + 1U);
  if (a_.profile != nullptr) {  // no profile: a plain socket (all rates zero)
    bc.rates = a_.profile->rates;
    bc.delay_min_ms = a_.profile->delay_min_ms;
    bc.delay_max_ms = a_.profile->delay_max_ms;
    bc.reorder_hold_ms = a_.profile->hold_ms;
  }
  bc.slots = slots_.data();
  bc.slot_count = 256;
  bc.data = data_.data();
  bc.data_len = static_cast<std::uint32_t>(data_.size());
  bc.unit_max = a_.mtu;
  tx_.assign(2048, 0U);
  rx_.assign(a_.mtu + 8U, 0U);
  if (tpp_host_bad_init(&bad_, &bc) != TPP_LINK_OK || tpp_host_bad_ops(&bad_, &ops_) != TPP_LINK_OK) return false;
  tpp_host_pump_config pc = {};
  pc.link = link_.link();
  pc.ops = &ops_;
  pc.tx_buf = tx_.data();
  pc.tx_cap = static_cast<std::uint32_t>(tx_.size());
  pc.rx_buf = rx_.data();
  pc.rx_cap = static_cast<std::uint32_t>(rx_.size());
  if (tpp_host_pump_init(&pump_, &pc) != TPP_LINK_OK) return false;
  now_ = Now();
  (void)link_.Up(now_);
  return true;
}

}  // namespace tpp_interop
