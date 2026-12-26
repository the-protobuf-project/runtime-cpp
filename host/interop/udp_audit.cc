// The lines of the UDP peers as ledger entries; see udp_audit.h.
#include "host/interop/udp_audit.h"

#include "host/interop/lp.h"
#include "host/soak/rng.h"

namespace tpp_interop {
namespace {
/// The words of a printed line without its time; sets *t to the time.
std::vector<std::string> Words(const std::string& line, std::uint64_t* t) {
  std::vector<std::string> w = Split(line);
  *t = 0;
  if (w.size() < 2U || !ParseU64(w[0], t)) return {};
  w.erase(w.begin());
  return w;
}

/// Begins the message of a start line: "start TAG ack|be|call LEN".
void Begin(const std::vector<std::string>& w, tpp_soak::Ledger& ledger) {
  std::uint64_t tag = 0, len = 0;
  if (w.size() != 4U || !ParseU64(w[1], &tag) || !ParseU64(w[3], &len) || tag > UINT32_MAX || len == 0U || len > tpp_soak::kMaxMessage) {
    ledger.Fail("malformed start line");
    return;
  }
  const std::uint32_t key = static_cast<std::uint32_t>(tag) >> 16U, counter = static_cast<std::uint32_t>(tag) & 0xFFFFU;
  if (key >= tpp_soak::kStreams || counter != ledger.Next(key)) {
    ledger.Fail("start line with tag %llu, but the next counter of its stream is %u", static_cast<unsigned long long>(tag), key < tpp_soak::kStreams ? ledger.Next(key) : 0U);
    return;
  }
  ledger.Begin(key, w[2] == "call" ? tpp_soak::Kind::kCall : (w[2] == "ack" ? tpp_soak::Kind::kAck : tpp_soak::Kind::kBe), static_cast<std::uint32_t>(len));
}

/// Adds the numbers of a counters line (retransmits, refused_busy, drop_no_slot) to rep.
void AddCounters(const std::vector<std::string>& w, tpp_soak::Report* rep) {
  std::uint64_t r = 0, b = 0, n = 0;
  if (w.size() != 11U || !ParseU64(w[3], &r) || !ParseU64(w[9], &b) || !ParseU64(w[10], &n)) return;
  rep->retransmits += static_cast<std::uint32_t>(r);
  rep->busy += static_cast<std::uint32_t>(b);
  rep->no_slot += static_cast<std::uint32_t>(n);
}
}  // namespace

void AuditUdp(const Printed printed[2], tpp_soak::Ledger& ledger, Sink& sink, tpp_soak::Report* rep) {
  std::uint64_t t = 0;
  for (int s = 0; s < 2; ++s) {
    for (const std::vector<std::string>& inc : printed[s]) {
      for (const std::string& line : inc) {
        const std::vector<std::string> w = Words(line, &t);
        if (!w.empty() && w[0] == "start") Begin(w, ledger);
      }
    }
  }
  for (int s = 0; s < 2; ++s) {
    for (std::size_t i = 0; i < printed[s].size(); ++i) {
      sink.Rebase(s, static_cast<std::uint32_t>(i) * 1000000U);
      for (const std::string& line : printed[s][i]) {
        const std::vector<std::string> w = Words(line, &t);
        ledger.now_ms = t;
        if (w.empty()) ledger.Fail("peer %c printed a line without a time: %s", s == 0 ? 'A' : 'B', line.c_str());
        else if (w[0] == "counters") AddCounters(w, rep);
        else if (w[0] == "error") ledger.Fail("peer %c: %s", s == 0 ? 'A' : 'B', line.c_str());
        else if (w[0] != "start" && w[0] != "taken" && w[0] != "finished") sink.OnEvent(s, w, nullptr);
      }
    }
  }
  ledger.Audit();
  for (int s = 0; s < 2; ++s) {
    rep->opened += sink.opened[s];
    for (unsigned i = 1; i < 6U; ++i) rep->lost[i] += sink.lost[s][i];
  }
}

}  // namespace tpp_interop
