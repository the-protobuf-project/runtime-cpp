// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/can/vectors/vec_run.cc
 * The runner of the function cases of can.linkvec (docs/vectors.md, "Function cases of
 * the CAN binding"): reads the file given as the argument, runs every function line
 * against the ISO-TP engine and prints FAIL lines and a total. Exit 0 when all pass, 1
 * when one fails, 2 for a usage or a file error. Usage: vec_run FILE
 * @ingroup link_can */
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "link/drivers/can/isotp.h"
#include "link/drivers/can/vectors/vec_util.hpp"
#include "tpp/link/codes.h"

namespace {

using namespace vec;

/// Vector "can_split": the frames one unit is split into, each in hex.
std::string can_split(const Args& a) {
  const std::vector<uint8_t> unit = unhex(a.at("unit"));
  tpp_isotp_split sp;
  tpp_isotp_frame f;
  if (tpp_isotp_split_begin(&sp, a.at("frame") == "fd", num(a, "txdl"), unit.data(),
                            static_cast<uint32_t>(unit.size())) != TPP_LINK_OK) {
    return "INVALID_ARGUMENT";
  }
  std::string out;
  while (tpp_isotp_split_next(&sp, &f) == 1) {
    out += (out.empty() ? "" : " ") + hex(f.data, f.len);
  }
  return out;
}

/// Vector "can_shape": the first frame's head, sizes and the count of consecutive frames
/// for a unit of len bytes.
std::string can_shape(const Args& a) {
  tpp_isotp_shape s;
  if (tpp_isotp_shape_of(a.at("frame") == "fd", num(a, "txdl"), num(a, "len"), &s) !=
      TPP_LINK_OK) {
    return "INVALID_ARGUMENT";
  }
  std::ostringstream o;
  o << "first=" << hex(s.first, s.first_pci) << " f=" << int(s.first_f)
    << " n1=" << s.first_bytes << " cfs=" << s.cfs << " lastseq=";
  if (s.cfs == 0) {
    return o.str() + "- lastf=-";
  }
  return (o << int(s.last_seq) << " lastf=" << int(s.last_f), o.str());
}

/** The word of a status: OK is the value computed by the caller, an error is its name. */
bool refused(int32_t rc, std::string* out) {
  if (rc == TPP_LINK_OK) {
    return false;
  }
  *out = "INVALID_ARGUMENT";
  return true;
}

/** Runs one function line; returns the result in the words of the file. */
std::string run(const std::string& fn, const Args& a, bool with_ctr) {
  if (fn == "can_fd_len") {
    return std::to_string(tpp_isotp_fd_len(num(a, "n")));
  }
  if (fn == "can_split") {
    return can_split(a);
  }
  if (fn == "can_shape") {
    return can_shape(a);
  }
  if (fn == "can_rx") {
    return can_rx(a, with_ctr);
  }
  if (fn == "can_fc_parse") {
    return can_fc_parse(a);
  }
  std::string r;
  if (fn == "can_fc_seq") {
    return can_fc_seq(a);
  }
  if (fn == "can_id_explicit") {
    return tpp_isotp_check_explicit(hexnum(a, "tx"), hexnum(a, "rx"),
                                    static_cast<int>(num(a, "bits"))) == TPP_LINK_OK
               ? "ok"
               : "INVALID_ARGUMENT";
  }
  if (fn == "can_fc") {
    if (refused(tpp_isotp_check_fc(num(a, "bs"), num(a, "stmin")), &r)) {
      return r;
    }
    uint8_t o[3];
    tpp_isotp_fc_make(o, static_cast<uint8_t>(num(a, "bs")),
                      static_cast<uint8_t>(num(a, "stmin")));
    return hex(o, 3);
  }
  if (fn == "can_id_fixed") {
    return refused(tpp_isotp_check_fixed(num(a, "p"), num(a, "ta"), num(a, "sa")), &r)
               ? r
               : id8(tpp_isotp_id_fixed(num(a, "p"), num(a, "ta"), num(a, "sa")));
  }
  if (fn == "can_id_pair") {
    if (refused(
            tpp_isotp_check_pair(num(a, "own"), num(a, "peer"), num(a, "p"), num(a, "q")),
            &r)) {
      return r;
    }
    return "tx=" + id8(tpp_isotp_id_fixed(num(a, "p"), num(a, "peer"), num(a, "own"))) +
           " rx=" + id8(tpp_isotp_id_fixed(num(a, "q"), num(a, "own"), num(a, "peer")));
  }
  if (fn == "can_id_accept") {
    return refused(tpp_isotp_check_pair(num(a, "own"), num(a, "peer"), 0, 0), &r) ? r
           : tpp_isotp_id_accept(
                 num(a, "own"), num(a, "peer"),
                 static_cast<uint32_t>(std::strtoul(a.at("id").c_str(), nullptr, 16)))
               ? "yes"
               : "no";
  }
  if (fn == "can_max_packet") {
    return refused(tpp_isotp_check_unit(num(a, "u")), &r)
               ? r
               : std::to_string(num(a, "u") - 4u);
  }
  if (fn == "can_unit_size") {
    return refused(tpp_isotp_check_unit(num(a, "u")), &r)
               ? r
               : std::to_string(tpp_isotp_unit_size(num(a, "u"), num(a, "peer")));
  }
  return "UNKNOWN FUNCTION";
}

/** The counters part of can_rx is a multiset: sort the names of both sides before
 * comparing. */
std::string canon(std::string s) {
  const size_t at = s.find("ctr=");
  if (at == std::string::npos || s.size() == at + 5) {
    return s;
  }
  std::vector<std::string> v;
  std::stringstream ss(s.substr(at + 4));
  for (std::string n; std::getline(ss, n, ',');) {
    v.push_back(n);
  }
  std::sort(v.begin(), v.end());
  s.resize(at + 4);
  for (size_t i = 0; i < v.size(); i++) {
    s += (i ? "," : "") + v[i];
  }
  return s;
}

}  // namespace

/// Runs every can_ line of the vector file and compares the result; 1 when one failed, 2
/// when the file cannot be read.
int main(int argc, char* const* argv) {
  std::ifstream in(argc == 2 ? argv[1] : "");
  if (!in) {
    std::fprintf(stderr, "usage: vec_run FILE (the file could not be read)\n");
    return 2;
  }
  std::map<std::string, int> total, bad;
  std::string line, name;
  int cases = 0, failed = 0;
  while (std::getline(in, line)) {
    if (line.rfind("case ", 0) == 0) {
      name = line.substr(5);
      cases++;
    }
    if (line.rfind("  can_", 0) != 0) {
      continue;
    }
    const size_t arrow = line.find(" -> ");
    std::stringstream head(line.substr(2, arrow - 2));
    std::string fn, tok;
    Args a;
    head >> fn;
    while (head >> tok) {
      a[tok.substr(0, tok.find('='))] = tok.substr(tok.find('=') + 1);
    }
    const std::string want = line.substr(arrow + 4);
    const std::string got = run(fn, a, want.find("ctr=") != std::string::npos);
    total[fn]++;
    if (canon(got) != canon(want)) {
      bad[fn]++;
      failed++;
      std::printf("FAIL %s: %s\n  want: %s\n  got:  %s\n", name.c_str(),
                  line.substr(2, std::min<size_t>(arrow, 150) - 2).c_str(), want.c_str(),
                  got.c_str());
    }
  }
  int lines = 0;
  for (const auto& p : total) {
    lines += p.second;
  }
  std::printf("can.linkvec: %d cases, %d function lines, %d failed\n", cases, lines,
              failed);
  return failed ? 1 : 0;
}
