// The grammar of a command line of "linkpeer 1"; see peer_parse.h.
#include "link/tests/interop/peer_parse.h"

#include <algorithm>
#include <cstring>

#include "link/tests/interop/lp.h"

namespace tpp_interop {
namespace {
/// A command and the kinds of its arguments: t = time (at most 2^63-1), s = u64 (the seed), n = u32, h = hex bytes, r = role A|B (0|1), k = ack|be (1|0).
struct Spec {
  /// Name on the wire.
  const char* name;
  /// One letter per argument.
  const char* args;
  /// True when the real-time profile has the command too.
  bool realtime;
};

/// The commands of linkpeer 1.
constexpr Spec kSpecs[] = {
    {"init", "rnnnnnnnns", true}, {"up", "t", false},       {"down", "t", false},      {"restart", "t", false},      {"close", "t", true},
    {"set_mtu", "tn", false},     {"rx", "th", false},      {"tick", "t", false},      {"poll", "t", false},         {"deadline", "", false},
    {"publish", "tnnknh", true},  {"call", "tnnnnh", true}, {"cancel", "tn", true},    {"reply", "tnnh", true},      {"ping", "tn", true},
    {"counters", "", true},       {"quit", "", true},
};

/// Parses the arguments of spec out of p->words[1..]; on failure returns the reason.
std::string ParseArgs(const Spec& s, Parsed* p) {
  const std::size_t want = std::strlen(s.args);
  if (p->words.size() != want + 1U) return std::string("usage: ") + s.name + " takes " + std::to_string(want) + " arguments";
  for (std::size_t i = 0; i < want; ++i) {
    const std::string& a = p->words[i + 1U];
    std::uint64_t v = 0;
    switch (s.args[i]) {
      case 'h':
        if (!FromHex(a, &p->b)) return "bad hex '" + a + "'";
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
        if (s.args[i] == 't' && v > INT64_MAX) return "time too large '" + a + "'";
    }
    p->n.push_back(v);
  }
  return "";
}
}  // namespace

Parsed ParseCommand(const std::string& line, bool realtime) {
  Parsed p;
  p.words = SplitStrict(line);
  if (p.words.empty()) {
    p.why = "empty line";
    return p;
  }
  if (std::find(p.words.begin(), p.words.end(), "") != p.words.end()) {
    p.why = "empty word (one space between words, none at the ends)";
    return p;
  }
  const Spec* spec = nullptr;
  for (const Spec& s : kSpecs) {
    if (p.words[0] == s.name && (s.realtime || !realtime)) spec = &s;
  }
  p.why = spec == nullptr ? "unknown command '" + p.words[0] + "'" + (realtime ? " (not in the real-time profile)" : "") : ParseArgs(*spec, &p);
  if (p.why.empty() && p.words[0] == "init" && ((p.n[2] & 1U) == 0U || p.n[2] > 15U)) {
    p.why = "bad flags " + p.words[3] + ": bit 0 is required, bits above 3 are unknown";
  }
  return p;
}

}  // namespace tpp_interop
