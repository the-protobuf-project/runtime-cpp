// The lines the two UDP peers printed, replayed into the soak ledger (the same checks as the lockstep run).
#ifndef TPP_HOST_INTEROP_UDP_AUDIT_H_
#define TPP_HOST_INTEROP_UDP_AUDIT_H_

#include <string>
#include <vector>

#include "host/interop/sink.h"
#include "host/soak/report.h"

namespace tpp_interop {

/// The lines one peer printed, one list per incarnation of its process (a killed and restarted peer has two); a line is "TIME words...".
using Printed = std::vector<std::vector<std::string>>;

/// Replays what both peers printed: every start line first (the ledger's Begin), then each peer's other lines in the order it printed them,
/// with the sessions of each incarnation numbered apart. Adds the counters lines to rep and runs the end-of-run audit of the ledger.
void AuditUdp(const Printed printed[2], tpp_soak::Ledger& ledger, Sink& sink, tpp_soak::Report* rep);

}  // namespace tpp_interop

#endif  // TPP_HOST_INTEROP_UDP_AUDIT_H_
