// The command interpreter of a peer; see peer_cmd.h and docs/interop.md section 3.
#include "host/interop/peer_cmd.h"

#include <cstring>

#include "host/interop/lp.h"

namespace tpp_interop {
namespace {
/// A command and the kinds of its arguments: t = u64 (a time or the seed), n = u32, h = hex bytes, r = role A|B (0|1), k = ack|be (1|0).
struct Spec {
  /// Name on the wire.
  const char* name;
  /// One letter per argument.
  const char* args;
};

/// The commands of linkpeer 1.
constexpr Spec kSpecs[] = {
    {"init", "rnnnnnnnnt"}, {"up", "t"},         {"down", "t"},        {"restart", "t"},   {"close", "t"},  {"set_mtu", "tn"},
    {"rx", "th"},           {"tick", "t"},       {"poll", "t"},        {"deadline", ""},   {"publish", "tnnknh"}, {"call", "tnnnnh"},
    {"cancel", "tn"},       {"reply", "tnnh"},   {"ping", "tn"},       {"counters", ""},   {"quit", ""},
};

/// Parses the arguments of spec out of w[1..]; on failure returns the reason.
std::string ParseArgs(const Spec& s, const std::vector<std::string>& w, std::vector<std::uint64_t>* n, std::vector<std::uint8_t>* b) {
  const std::size_t want = std::strlen(s.args);
  if (w.size() != want + 1U) return std::string("usage: ") + s.name + " takes " + std::to_string(want) + " arguments";
  for (std::size_t i = 0; i < want; ++i) {
    const std::string& a = w[i + 1U];
    std::uint64_t v = 0;
    switch (s.args[i]) {
      case 'h':
        if (!FromHex(a, b)) return "bad hex '" + a + "'";
        continue;
      case 'r':
        if (a != "A" && a != "B") return "bad role '" + a + "'";
        v = a == "B" ? 1U : 0U;
        break;
      case 'k':
        if (a != "ack" && a != "be") return "bad kind '" + a + "'";
        v = a == "ack" ? 1U : 0U;
        break;
      default:
        if (!ParseU64(a, &v)) return "bad number '" + a + "'";
        if (s.args[i] == 'n' && v > UINT32_MAX) return "number too large '" + a + "'";
    }
    n->push_back(v);
  }
  return "";
}
}  // namespace

Peer::Peer(Fault fault) : link_(&Peer::Collect, this) { link_.fault = fault; }

void Peer::Collect(void* ctx, const std::string& line) { static_cast<Peer*>(ctx)->out_ += line + "\n"; }

std::string Peer::Handle(const std::string& line) {
  out_.clear();
  const std::vector<std::string> w = Split(line);
  const Spec* spec = nullptr;
  for (const Spec& s : kSpecs) {
    if (!w.empty() && w[0] == s.name) spec = &s;
  }
  std::vector<std::uint64_t> n;
  std::vector<std::uint8_t> b;
  std::string why = w.empty() ? "empty line" : (spec == nullptr ? "unknown command '" + w[0] + "'" : ParseArgs(*spec, w, &n, &b));
  if (why.empty() && !link_.ready() && w[0] != "init" && w[0] != "quit") why = "not initialised";
  if (!why.empty()) return "err " + why + "\n";
  const std::int32_t rc = Run(w[0], n, b);
  return out_ + "rc " + std::to_string(rc) + "\nok\n";
}

std::int32_t Peer::Run(const std::string& c, const std::vector<std::uint64_t>& n, const std::vector<std::uint8_t>& b) {
  const auto u = [&n](std::size_t i) { return static_cast<std::uint32_t>(n[i]); };
  if (c == "init") {
    LinkSetup s;
    s.role = u(0);
    s.unit = u(1), s.flags = u(2), s.channels = u(3), s.max_message = u(4), s.rx_slots = u(5), s.tx_slots = u(6), s.max_calls = u(7), s.ids = u(8);
    s.seed = n[9];
    return link_.Init(s);
  }
  if (c == "quit") quit_ = true;
  if (c == "up") return link_.Up(n[0]);
  if (c == "down") return link_.Down(n[0]);
  if (c == "restart") return link_.Restart(n[0]);
  if (c == "close") return link_.Close(n[0]);
  if (c == "set_mtu") return link_.SetMtu(n[0], u(1));
  if (c == "rx") return link_.Receive(b, n[0]);
  if (c == "tick") return link_.Tick(n[0]);
  if (c == "poll") {
    std::vector<std::uint8_t> unit;
    const std::int32_t rc = link_.Poll(n[0], &unit);
    out_ += unit.empty() ? "none\n" : "unit " + ToHex(unit.data(), unit.size()) + "\n";
    return rc;
  }
  if (c == "deadline") {
    const std::uint64_t d = link_.Deadline();
    out_ += d == UINT64_MAX ? "none\n" : "deadline " + std::to_string(d) + "\n";
  } else if (c == "publish") {
    return link_.Publish(n[0], u(1), u(2), n[3] != 0U, u(4), b);
  } else if (c == "call") {
    return link_.Call(n[0], u(1), u(2), u(3), u(4), b);
  } else if (c == "cancel") {
    return link_.Cancel(n[0], u(1));
  } else if (c == "reply") {
    return link_.Reply(n[0], u(1), u(2), b);
  } else if (c == "ping") {
    return link_.Ping(n[0], u(1));
  } else if (c == "counters") {
    tpp_link_counters k;
    const std::int32_t rc = link_.Counters(&k);
    out_ += "counters";
    for (const std::uint32_t v : {k.packets_in, k.packets_out, k.retransmits, k.sessions_opened, k.sessions_lost, k.would_block, k.calls_expired, k.handler_bad_result, k.refused_busy, k.drop_no_slot}) out_ += " " + std::to_string(v);
    out_ += "\n";
    return rc;
  }
  return TPP_LINK_OK;
}

}  // namespace tpp_interop
