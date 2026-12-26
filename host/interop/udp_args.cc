// The command line of the UDP mode; see udp_args.h.
#include "host/interop/udp_args.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "host/interop/lp.h"
#include "host/interop/run.h"

namespace tpp_interop {
namespace {
/// Splits s at c.
std::vector<std::string> Cut(const std::string& s, char c) {
  std::vector<std::string> v(1);
  for (const char x : s) {
    if (x == c) v.emplace_back();
    else v.back().push_back(x);
  }
  return v;
}

/// Parses "OFFSET_MS:SKIP1,SKIP2,SKIP3:C0,C1,C2,C3,C4,C5".
bool ParseResume(const std::string& s, UdpArgs* a) {
  const std::vector<std::string> p = Cut(s, ':');
  if (p.size() != 3U) return false;
  const std::vector<std::string> skip = Cut(p[1], ','), counters = Cut(p[2], ',');
  if (skip.size() != 3U || counters.size() != 6U || !ParseU64(p[0], &a->offset_ms)) return false;
  for (std::size_t i = 0; i < 9U; ++i) {
    std::uint64_t v = 0;
    if (!ParseU64(i < 3U ? skip[i] : counters[i - 3U], &v) || v > 65535U) return false;
    (i < 3U ? a->skip[i] : a->counters[i - 3U]) = static_cast<std::uint32_t>(v);
  }
  return true;
}
}  // namespace

bool ParseUdpArgs(int argc, char** argv, UdpArgs* a) {
  bool ok = true, role = false, seed = false, messages = false, ports = false;
  a->profile = tpp_soak::FindProfile("mild");
  for (int i = 1; i < argc && ok; ++i) {
    const std::string w = argv[i];
    const char* v = i + 1 < argc ? argv[i + 1] : "";
    std::uint64_t n = 0;
    if (w == "--udp" && i + 2 < argc) {
      std::uint64_t l = 0, p = 0;
      ok = ParseU64(argv[i + 1], &l) && ParseU64(argv[i + 2], &p) && l >= 1U && l <= 65535U && p >= 1U && p <= 65535U;
      a->local = static_cast<std::uint32_t>(l);
      a->peer = static_cast<std::uint32_t>(p);
      ports = true;
      i += 2;
    } else if (w == "--role") {
      ok = std::strcmp(v, "A") == 0 || std::strcmp(v, "B") == 0;
      a->role = std::strcmp(v, "B") == 0 ? 1U : 0U;
      role = true;
      ++i;
    } else if (w == "--seed") {
      ok = ParseU64(v, &a->seed);
      seed = true;
      ++i;
    } else if (w == "--messages" || w == "--mtu") {
      ok = ParseU64(v, &n) && n <= 65000U && (w == "--messages" ? n > 0U : (n == 0U || n >= 24U));
      (w == "--messages" ? a->messages : a->mtu) = static_cast<std::uint32_t>(n);
      messages = messages || w == "--messages";
      ++i;
    } else if (w == "--profile") {
      a->profile = tpp_soak::FindProfile(v);
      ok = a->profile != nullptr || std::strcmp(v, "none") == 0;
      ++i;
    } else if (w == "--resume") {
      ok = ParseResume(v, a);
      ++i;
    } else if (w == "--fault") {
      a->fault = std::strcmp(v, "dup-delivery") == 0 ? Fault::kDupDelivery : (std::strcmp(v, "drop-done") == 0 ? Fault::kDropDone : Fault::kNone);
      ok = a->fault != Fault::kNone;
      ++i;
    } else {
      ok = false;
    }
  }
  if (!ok || !role || !seed || !messages || !ports) {
    std::fprintf(stderr, "peer --udp LOCAL_PORT PEER_PORT --role A|B --seed S --messages M [--mtu N] [--profile mild|harsh|reorder-heavy|none] [--resume OFFSET:S1,S2,S3:C0,..,C5] [--fault F]\n");
    return false;
  }
  if (a->mtu == 0U) {
    RunOptions o;
    o.seed = a->seed;
    a->mtu = UnitSize(o);
  }
  return true;
}

}  // namespace tpp_interop
