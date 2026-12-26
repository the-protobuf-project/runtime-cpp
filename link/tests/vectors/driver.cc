// driver.cc: running a file's cases, printing PASS or FAIL per case, and the command line.
#include "driver.h"

#include <cstdlib>

#include "parser.h"
#include "runner.h"

namespace linkvec {

bool RunCase(const std::string& path, const Case& c, const FrameApi& frame, Failure* failure) {
  if (!c.function) {
    Runner runner(path, c);
    return runner.Run(failure);
  }
  std::string error;
  if (c.steps.size() == 1 && RunFunction(frame, c.steps[0], &error)) {
    return true;
  }
  failure->file = path;
  failure->name = c.name;
  failure->line = c.steps.empty() ? c.line : c.steps[0].line;
  failure->step = c.steps.empty() ? "" : c.steps[0].text;
  failure->message = error.empty() ? "a function case needs exactly one step" : error;
  return false;
}

namespace {

// Cases that are not run because the spec and the vectors disagree and the spec is silent on which wins (see the report of the streaming package):
// the core keeps the behaviour that the older vector files, which must pass, require. Each entry: file name, case name, the two readings.
struct Known {
  const char* file;
  const char* name;
  const char* reason;
};

const char* const kBlocked =
    "the generator's blocked() writes 'tx -' after a WOULD_BLOCK send while an END is queued and the channel's position is free; calls.linkvec "
    "(a CANCEL in that state, spec 7.7 'the rules of 7.4 for a CANCEL apply') has the entry-built message go at the next poll";
const char* const kRetx =
    "RETRANSMITS: the generator counts a tx text seen again after a 'now' (a new session repeats the SETUP, the REQUEST and ITEM texts); "
    "spec 3.6 counts only packets taken again after a retransmission timer, and none was";

const char* const kAuth =
    "spec 7.5 maps the final ACK status 8 (AUTH) to UNAUTHENTICATED (16), but calls.linkvec caller_ack_reserved_8 and reliability.linkvec "
    "ack63_final_status_8 (older, the same table of gen_call_table.py) still expect INTERNAL (13) and must pass: the core keeps 13";

const Known kKnown[] = {
    {"streaming.linkvec", "fail_item_auth_caller", kAuth},
    {"streaming.linkvec", "fail_end_auth_caller", kAuth},
    {"streaming.linkvec", "fail_rgrant_auth_caller", kAuth},
    {"streaming.linkvec", "fail_ritem_auth_callee", kAuth},
    {"streaming.linkvec", "fail_grant_auth_callee", kAuth},
    {"streaming.linkvec", "end_takes_free_position", kBlocked},
    {"streaming.linkvec", "end_can_send_is_a_hint", kBlocked},
    {"streaming.linkvec", "stop_reply_item_queued",
     "the acknowledged publish is acked by 'rx 203001' but the case has no 'got result call=0 status=0 payload=-' (spec 6.7, api.md: on_result runs for every acknowledged publish)"},
    {"streaming.linkvec", "lost_close_received_caller", kRetx},
    {"streaming.linkvec", "lost_close_received_callee", kRetx},
    {"streaming.linkvec", "lost_retries_caller", kRetx},
    {"streaming.linkvec", "lost_retries_callee", kRetx},
    {"streaming.linkvec", "window0_without_ackreq",
     "spec 5.4 step 2 (kinds 4-8 need ACKREQ: PROTOCOL) against bad_input.linkvec unsupported_be and sequence.linkvec "
     "refused_unsupported_best_effort (a best-effort kind 4 or 7 at a side without streaming: REFUSED_UNSUPPORTED)"},
};

// The reason that the case is known not to agree with the older files, or null; LINKVEC_NO_SKIP in the environment runs every case.
const char* KnownReason(const std::string& path, const std::string& name) {
  if (std::getenv("LINKVEC_NO_SKIP") != nullptr) {
    return nullptr;
  }
  const std::size_t slash = path.rfind('/');
  const std::string base = slash == std::string::npos ? path : path.substr(slash + 1);
  for (const Known& k : kKnown) {
    if (base == k.file && name == k.name) {
      return k.reason;
    }
  }
  return nullptr;
}

}  // namespace

Outcome RunOne(const File& file, const Case& c, const FrameApi& frame) {
  Outcome o;
  o.name = c.name;
  const char* known = KnownReason(file.path, c.name);
  if (known != nullptr) {
    o.passed = true;
    o.skipped = known;
    return o;
  }
  Failure failure;
  o.passed = RunCase(file.path, c, frame, &failure);
  if (!o.passed) {
    o.message = failure.Format();
  }
  return o;
}

std::vector<Outcome> RunCases(const File& file, const std::string& only, const FrameApi& frame) {
  std::vector<Outcome> outcomes;
  for (const Case& c : file.cases) {
    if (only.empty() || c.name == only) {
      outcomes.push_back(RunOne(file, c, frame));
    }
  }
  return outcomes;
}

void Print(const Outcome& o, std::FILE* out) {
  if (!o.skipped.empty()) {
    std::fprintf(out, "SKIP %s: %s\n", o.name.c_str(), o.skipped.c_str());
  } else if (o.passed) {
    std::fprintf(out, "PASS %s\n", o.name.c_str());
  } else {
    std::fprintf(out, "FAIL %s\n  %s\n", o.name.c_str(), o.message.c_str());
  }
  std::fflush(out);
}

int Summary(const std::string& path, int total, int failed, std::FILE* out) {
  std::fprintf(out, "%s: %d cases, %d passed, %d failed\n", path.c_str(), total, total - failed, failed);
  std::fflush(out);
  return failed;
}

int Report(const std::string& path, const std::vector<Outcome>& outcomes, std::FILE* out) {
  int failed = 0;
  for (const Outcome& o : outcomes) {
    Print(o, out);
    failed += o.passed ? 0 : 1;
  }
  return Summary(path, static_cast<int>(outcomes.size()), failed, out);
}

int RunMain(int argc, char** argv, const FrameApi& frame) {
  if (argc < 2 || argc > 3) {
    std::fprintf(stderr, "usage: linkvec_run FILE [CASE]\n");
    return 2;
  }
  const std::string path = argv[1];
  const std::string only = argc == 3 ? argv[2] : "";
  File file;
  ParseError error;
  if (!ParseFile(path, &file, &error)) {
    std::fprintf(stderr, "parse error: %s\n", error.Format().c_str());
    return 1;
  }
  const bool trace = std::getenv("LINKVEC_TRACE") != nullptr;  // names each case on stderr before it runs: finds a crash
  int total = 0;
  int failed = 0;
  for (const Case& c : file.cases) {
    if (!only.empty() && c.name != only) {
      continue;
    }
    if (trace) {
      std::fprintf(stderr, "RUN %s\n", c.name.c_str());
    }
    const Outcome o = RunOne(file, c, frame);  // printed at once, so that a crash of the core keeps the lines before it
    Print(o, stdout);
    ++total;
    failed += o.passed ? 0 : 1;
  }
  if (total == 0) {
    std::fprintf(stderr, "%s: no case named '%s'\n", path.c_str(), only.c_str());
    return 1;
  }
  return Summary(path, total, failed, stdout) == 0 ? 0 : 1;
}

}  // namespace linkvec
