// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/tests/interop/peer/peer_cmd.cc The command interpreter of a peer; see
 * peer_cmd.h and docs/interop.md section 3. @ingroup link_tests */
#include "link/tests/interop/peer/peer_cmd.h"

#include "link/tests/interop/peer/lp.h"
#include "link/tests/interop/peer/peer_parse.h"

namespace tpp_interop {

/// A peer whose link writes its lines into the answer, with fault applied to what it
/// writes.
Peer::Peer(Fault fault) : link_(&Peer::Collect, this) {
  link_.fault = fault;
}

/// Adds line, and a newline, to the answer of the peer behind ctx.
void Peer::Collect(void* ctx, const std::string& line) {
  static_cast<Peer*>(ctx)->out_ += line + "\n";
}

/// Runs one command line. @return the lines it wrote, then "rc N" and "ok"; or "err WHY"
/// for a bad line or a command before init
std::string Peer::Handle(const std::string& line) {
  out_.clear();
  const Parsed p = ParseCommand(line, false);
  std::string why = p.why;
  if (why.empty() && !link_.ready() && p.words[0] != "init" && p.words[0] != "quit") {
    why = "not initialised";
  }
  if (!why.empty()) {
    return "err " + why + "\n";
  }
  const std::int32_t rc = Run(p.words[0], p.n, p.b);
  return out_ + "rc " + std::to_string(rc) + "\nok\n";
}

/// Runs command c with its numbers n and bytes b on the link, writing what poll, deadline
/// and counters show. @return the status of the link call, TPP_LINK_OK for one without
std::int32_t Peer::Run(const std::string& c, const std::vector<std::uint64_t>& n,
                       const std::vector<std::uint8_t>& b) {
  const auto u = [&n](std::size_t i) { return static_cast<std::uint32_t>(n[i]); };
  if (c == "init") {
    return link_.Init(SetupOf(n));
  }
  if (c == "quit") {
    quit_ = true;
  }
  if (c == "up") {
    return link_.Up(n[0]);
  }
  if (c == "down") {
    return link_.Down(n[0]);
  }
  if (c == "restart") {
    return link_.Restart(n[0]);
  }
  if (c == "close") {
    return link_.Close(n[0]);
  }
  if (c == "set_mtu") {
    return link_.SetMtu(n[0], u(1));
  }
  if (c == "rx") {
    return link_.Receive(b, n[0]);
  }
  if (c == "tick") {
    return link_.Tick(n[0]);
  }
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
  } else if (c == "item") {
    return link_.Item(n[0], u(1), b);
  } else if (c == "end") {
    return link_.End(n[0], u(1));
  } else if (c == "ritem") {
    return link_.Ritem(n[0], u(1), b);
  } else if (c == "consume") {
    return link_.Consume(n[0], u(1), u(2), u(3));
  } else if (c == "ping") {
    return link_.Ping(n[0], u(1));
  } else if (c == "counters") {
    tpp_link_counters k;
    const std::int32_t rc = link_.Counters(&k);
    out_ += CountersLine(k) + "\n";
    return rc;
  }
  return TPP_LINK_OK;
}

}  // namespace tpp_interop
