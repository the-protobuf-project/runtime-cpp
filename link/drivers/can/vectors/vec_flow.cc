// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/drivers/can/vectors/vec_flow.cc
 * The helpers and the stateful functions of the runner of can.linkvec (see vec_run.cc):
 * hex, numbers, can_fc_parse, can_rx and can_fc_seq. Tests only.
 * @ingroup link_can */
#include <cstdio>
#include <cstdlib>
#include <sstream>

#include "link/drivers/can/isotp.h"
#include "link/drivers/can/vectors/vec_util.hpp"

namespace vec {

/// The bytes of hex text s; none for "-".
std::vector<uint8_t> unhex(const std::string& s) {
  std::vector<uint8_t> out;
  if (s == "-") {
    return out;
  }
  for (size_t i = 0; i + 1 < s.size(); i += 2) {
    out.push_back(
        static_cast<uint8_t>(std::strtoul(s.substr(i, 2).c_str(), nullptr, 16)));
  }
  return out;
}

/// The n bytes at d as upper-case hex.
std::string hex(const uint8_t* d, size_t n) {
  std::string s;
  char b[3];
  for (size_t i = 0; i < n; i++) {
    std::snprintf(b, sizeof b, "%02X", d[i]);
    s += b;
  }
  return s.empty() ? "-" : s;
}

/// id as 8 hex digits.
std::string id8(uint32_t id) {
  char b[16];
  std::snprintf(b, sizeof b, "%08X", id);
  return b;
}

/// The number of argument k of a vector line (decimal or 0x hex).
uint32_t num(const Args& a, const char* k) {
  return static_cast<uint32_t>(std::strtoul(a.at(k).c_str(), nullptr, 0));
}

/// can_fc_parse of a vector: parses the flow control frame and gives the result as the
/// vectors write it.
std::string can_fc_parse(const Args& a) {
  const std::vector<uint8_t> fr = unhex(a.at("frame"));
  uint8_t bs = 0, st = 0;
  switch (tpp_isotp_fc_parse(fr.data(), static_cast<uint32_t>(fr.size()), &bs, &st)) {
    case TPP_ISOTP_FC_CTS:
      return "cts bs=" + std::to_string(bs) + " stmin=" + std::to_string(st);
    case TPP_ISOTP_FC_WAIT:
      return "wait";
    case TPP_ISOTP_FC_OVFLW:
      return "ovflw";
    case TPP_ISOTP_FC_ABORT:
      return "abort";
    default:
      return "bad_frame";
  }
}

/** can_rx: the items (fc:, unit:) in order, then ctr= with the names of the counters that
 * went up. A line with no ctr= in the expected result does not check the counters. */
std::string can_rx(const Args& a, bool with_ctr) {
  std::vector<uint8_t> buf(70000);
  tpp_isotp_counters c{};
  tpp_isotp_rx rx;
  tpp_isotp_rx_out out;
  std::string items;
  tpp_isotp_rx_init(&rx, buf.data(), static_cast<uint32_t>(buf.size()),
                    num(a, "max_packet"), static_cast<uint8_t>(num(a, "bs")),
                    static_cast<uint8_t>(num(a, "stmin")), &c);
  std::stringstream fs(a.at("frames"));
  for (std::string fr; std::getline(fs, fr, ',');) {
    const std::vector<uint8_t> d = unhex(fr);
    tpp_isotp_rx_frame(&rx, 0, d.data(), static_cast<uint32_t>(d.size()),
                       num(a, "room") != 0, &out);
    if (out.has_fc) {
      items += " fc:" + hex(out.fc, 3);
    }
    if (out.unit != nullptr) {
      items += " unit:" + hex(out.unit, out.unit_len);
    }
  }
  std::vector<std::string> names;
  const std::pair<const char*, uint32_t> all[] = {{"CAN_BAD_FRAME", c.bad_frame},
                                                  {"CAN_UNEXPECTED", c.unexpected},
                                                  {"CAN_SEQ", c.seq},
                                                  {"CAN_RX_FULL", c.rx_full}};
  for (const auto& p : all) {
    names.insert(names.end(), p.second, p.first);
  }
  std::string ctr;
  for (const auto& n : names) {
    ctr += (ctr.empty() ? "" : ",") + n;
  }
  if (!with_ctr) {
    return items.empty() ? "-" : items.substr(1);
  }
  return (items.empty() ? std::string() : items.substr(1) + " ") +
         "ctr=" + (ctr.empty() ? "-" : ctr);
}

/** A number written in hex (an identifier). */
uint32_t hexnum(const Args& a, const char* k) {
  return static_cast<uint32_t>(std::strtoul(a.at(k).c_str(), nullptr, 16));
}

/** can_fc_seq: the FCs of a sender in a series; see docs/vectors.md. */
std::string can_fc_seq(const Args& a) {
  tpp_isotp_counters c{};
  uint8_t waits = 0, bs = 0, st = 0;
  bool waiting = true;
  std::string items;
  std::stringstream fs(a.at("frames"));
  for (std::string fr; std::getline(fs, fr, ',');) {
    const std::vector<uint8_t> d = unhex(fr);
    const tpp_isotp_fc_kind k = tpp_isotp_fc_step(
        &waits, d.data(), static_cast<uint32_t>(d.size()), &bs, &st, &c);
    waiting = k == TPP_ISOTP_FC_WAIT || k == TPP_ISOTP_FC_BAD;
    if (k == TPP_ISOTP_FC_CTS) {
      items += " cts:" + std::to_string(bs) + ":" + std::to_string(st);
    }
    if (k == TPP_ISOTP_FC_ABORT) {
      items += " abort";
      break;
    }
  }
  if (items.size() < 6 || items.compare(items.size() - 6, 6, " abort") != 0) {
    items += waiting ? " waiting" : "";
  }
  const std::string ctr = std::string(c.bad_frame != 0 ? "CAN_BAD_FRAME" : "") +
                          (c.bad_frame != 0 && c.fc_abort != 0 ? "," : "") +
                          (c.fc_abort != 0 ? "CAN_FC_ABORT" : "");
  return items.substr(1) + " ctr=" + (ctr.empty() ? "-" : ctr);
}

}  // namespace vec
