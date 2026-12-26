// The UDP mode of the peer: the same seeded traffic as the lockstep run, against the wall clock; see peer_udp.h.
#include "host/interop/peer_udp.h"

#include <poll.h>
#include <unistd.h>

#include <algorithm>
#include <cstdio>

#include "host/interop/lp.h"
#include "host/interop/run.h"
#include "host/interop/sink.h"
#include "host/interop/udp_peer.h"
#include "host/soak/rng.h"

namespace tpp_interop {

UdpPeer::UdpPeer(const UdpArgs& a)
    : a_(a), link_(&UdpPeer::Emit, this), feed_(tpp_soak::MakeSchedule(a.seed, a.messages, kStart, true), static_cast<int>(a.role), a.skip), t0_(std::chrono::steady_clock::now()) {}

std::uint64_t UdpPeer::Now() const {
  return kStart + a_.offset_ms + static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0_).count());
}

void UdpPeer::Print(const std::string& line) const {
  std::printf("%llu %s\n", static_cast<unsigned long long>(now_), line.c_str());
  std::fflush(stdout);
}

void UdpPeer::Emit(void* ctx, const std::string& line) {
  UdpPeer* p = static_cast<UdpPeer*>(ctx);
  if (line.compare(0, 5, "done ") == 0 || line.compare(0, 7, "result ") == 0) --p->pending_;
  p->Print(line);
}

void UdpPeer::OnRequest(void* ctx, const tpp_link_request* r) {
  UdpPeer* p = static_cast<UdpPeer*>(ctx);
  if (r->payload_len == 0U || r->id < tpp_soak::kFirstId || r->channel < 1U || r->channel > tpp_soak::kChannels) return;  // the ledger will name it
  const std::uint32_t counter = (r->id - tpp_soak::kFirstId) | (static_cast<std::uint32_t>(r->payload[0]) << 8U);
  const Owing w{r->call_id, tpp_soak::Key(1U - p->a_.role, r->channel, false), counter};
  if (!p->TryReply(w)) p->owed_.push_back(w);
}

bool UdpPeer::TryReply(const Owing& w) {
  const std::uint32_t n = tpp_soak::ReplyLen(a_.seed, w.key, w.counter);
  std::vector<std::uint8_t> buf(n);
  tpp_soak::FillPayload(a_.seed, tpp_soak::ReplyKey(w.key), w.counter, n, buf.data());
  return link_.Reply(now_, w.call, 0, buf) != TPP_LINK_E_WOULD_BLOCK;
}

void UdpPeer::Retry() {
  if (lost_seen_ != link_.lost) owed_.clear();
  lost_seen_ = link_.lost;
  for (std::size_t n = owed_.size(); n > 0U; --n) {
    const Owing w = owed_.front();
    owed_.pop_front();
    if (!TryReply(w)) owed_.push_back(w);
  }
}

std::int32_t UdpPeer::Send(const tpp_soak::Item& it) {
  const std::uint32_t key = tpp_soak::Key(it.node, it.chan, it.kind == tpp_soak::Kind::kBe);
  std::uint32_t& next = counters_[key - 6U * a_.role];
  std::vector<std::uint8_t> p(it.len);
  tpp_soak::FillPayload(a_.seed, key, next, it.len, p.data());
  const std::uint32_t tag = MakeTag(key, next), id = tpp_soak::kFirstId + (next & 0xFFU);
  const std::uint32_t deadline = 3000U + static_cast<std::uint32_t>(tpp_soak::Mix(a_.seed ^ key ^ (static_cast<std::uint64_t>(next) << 20)) % 27000U);
  const bool call = it.kind == tpp_soak::Kind::kCall;
  const std::int32_t rc = call ? link_.Call(now_, it.chan, id, deadline, tag, p) : link_.Publish(now_, it.chan, id, it.kind == tpp_soak::Kind::kAck, tag, p);
  if (rc == TPP_LINK_OK) {
    Print("start " + std::to_string(tag) + " " + (call ? "call " : (it.kind == tpp_soak::Kind::kAck ? "ack " : "be ")) + std::to_string(it.len));
    ++next;
    if (it.kind != tpp_soak::Kind::kBe) ++pending_;
  } else if (rc != TPP_LINK_E_WOULD_BLOCK && rc != TPP_LINK_E_NOT_OPEN) {
    Print("taken " + std::to_string(it.chan));  // dropped or skipped: it leaves its queue without a start
  }
  return rc;
}

bool UdpPeer::Sleep() {
  const std::uint64_t d = std::min(link_.Deadline(), tpp_host_bad_next_deadline(&bad_));
  const int ms = d <= now_ ? 1 : static_cast<int>(std::min<std::uint64_t>(d - now_, 5U));
  pollfd fds[2] = {{udp_.fd, POLLIN, 0}, {0, POLLIN, 0}};
  if (poll(fds, 2, ms) <= 0 || (fds[1].revents & (POLLIN | POLLHUP)) == 0) return false;
  char b[256];
  const ssize_t n = read(0, b, sizeof b);
  return n <= 0 || std::string(b, static_cast<std::size_t>(n)).find("quit") != std::string::npos;
}

int UdpPeer::Run() {
  if (!Setup()) return 1;
  for (;;) {
    now_ = Now();
    (void)feed_.Pump(now_, [this](const tpp_soak::Item& it) { return Send(it); });
    if (!feed_.error.empty()) Print("error " + feed_.error);
    Retry();
    (void)tpp_host_bad_advance(&bad_, now_);
    (void)tpp_host_pump_step(&pump_, now_);
    if (!finished_ && feed_.Done() && pending_ <= 0) {
      finished_ = true;
      Print("finished");
    }
    if (Sleep()) break;
  }
  tpp_link_counters k;
  (void)link_.Counters(&k);
  std::string c = "counters";
  for (const std::uint32_t v : {k.packets_in, k.packets_out, k.retransmits, k.sessions_opened, k.sessions_lost, k.would_block, k.calls_expired, k.handler_bad_result, k.refused_busy, k.drop_no_slot}) c += " " + std::to_string(v);
  Print(c);
  return 0;
}

int RunUdpPeer(int argc, char** argv) {
  UdpArgs a;
  if (!ParseUdpArgs(argc, argv, &a)) return 2;
  UdpPeer peer(a);
  return peer.Run();
}

}  // namespace tpp_interop
