/**
 * @file vec_run.cc
 * The runner of the function cases of can.linkvec (docs/vectors.md, "Function cases of the CAN binding"): reads the file given as the argument, runs every function line against
 * the ISO-TP engine and prints FAIL lines and a total. Exit 0 when all pass, 1 when one fails, 2 for a usage or a file error.
 * Usage: vec_run FILE
 */
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <vector>

#include "link/drivers/can/isotp.h"
#include "tpp/link/codes.h"

namespace {

using Args = std::map<std::string, std::string>;

/** The bytes of a hex string; "-" is none. */
std::vector<uint8_t> unhex(const std::string &s) {
    std::vector<uint8_t> out;
    if (s == "-") return out;
    for (size_t i = 0; i + 1 < s.size(); i += 2) out.push_back(static_cast<uint8_t>(std::strtoul(s.substr(i, 2).c_str(), nullptr, 16)));
    return out;
}

std::string hex(const uint8_t *d, size_t n) {
    std::string s;
    char b[3];
    for (size_t i = 0; i < n; i++) {
        std::snprintf(b, sizeof b, "%02X", d[i]);
        s += b;
    }
    return s.empty() ? "-" : s;
}

std::string id8(uint32_t id) {
    char b[16];
    std::snprintf(b, sizeof b, "%08X", id);
    return b;
}

uint32_t num(const Args &a, const char *k) { return static_cast<uint32_t>(std::strtoul(a.at(k).c_str(), nullptr, 0)); }

std::string can_split(const Args &a) {
    const std::vector<uint8_t> unit = unhex(a.at("unit"));
    tpp_isotp_split sp;
    tpp_isotp_frame f;
    if (tpp_isotp_split_begin(&sp, a.at("frame") == "fd", num(a, "txdl"), unit.data(), static_cast<uint32_t>(unit.size())) != TPP_LINK_OK) return "INVALID_ARGUMENT";
    std::string out;
    while (tpp_isotp_split_next(&sp, &f) == 1) out += (out.empty() ? "" : " ") + hex(f.data, f.len);
    return out;
}

std::string can_shape(const Args &a) {
    tpp_isotp_shape s;
    if (tpp_isotp_shape_of(a.at("frame") == "fd", num(a, "txdl"), num(a, "len"), &s) != TPP_LINK_OK) return "INVALID_ARGUMENT";
    std::ostringstream o;
    o << "first=" << hex(s.first, s.first_pci) << " f=" << int(s.first_f) << " n1=" << s.first_bytes << " cfs=" << s.cfs << " lastseq=";
    if (s.cfs == 0) return o.str() + "- lastf=-";
    return (o << int(s.last_seq) << " lastf=" << int(s.last_f), o.str());
}

std::string can_fc_parse(const Args &a) {
    const std::vector<uint8_t> fr = unhex(a.at("frame"));
    uint8_t bs = 0, st = 0;
    switch (tpp_isotp_fc_parse(fr.data(), static_cast<uint32_t>(fr.size()), &bs, &st)) {
        case TPP_ISOTP_FC_CTS: return "cts bs=" + std::to_string(bs) + " stmin=" + std::to_string(st);
        case TPP_ISOTP_FC_WAIT: return "wait";
        case TPP_ISOTP_FC_OVFLW: return "ovflw";
        case TPP_ISOTP_FC_ABORT: return "abort";
        default: return "bad_frame";
    }
}

/** can_rx: the items (fc:, unit:) in order, then ctr= with the names of the counters that went up. A line with no ctr= in the expected result does not check the counters. */
std::string can_rx(const Args &a, bool with_ctr) {
    std::vector<uint8_t> buf(70000);
    tpp_isotp_counters c{};
    tpp_isotp_rx rx;
    tpp_isotp_rx_out out;
    std::string items;
    tpp_isotp_rx_init(&rx, buf.data(), static_cast<uint32_t>(buf.size()), num(a, "max_packet"), static_cast<uint8_t>(num(a, "bs")), static_cast<uint8_t>(num(a, "stmin")), &c);
    std::stringstream fs(a.at("frames"));
    for (std::string fr; std::getline(fs, fr, ',');) {
        const std::vector<uint8_t> d = unhex(fr);
        tpp_isotp_rx_frame(&rx, 0, d.data(), static_cast<uint32_t>(d.size()), num(a, "room") != 0, &out);
        if (out.has_fc) items += " fc:" + hex(out.fc, 3);
        if (out.unit != nullptr) items += " unit:" + hex(out.unit, out.unit_len);
    }
    std::vector<std::string> names;
    const std::pair<const char *, uint32_t> all[] = {{"CAN_BAD_FRAME", c.bad_frame}, {"CAN_UNEXPECTED", c.unexpected}, {"CAN_SEQ", c.seq}, {"CAN_RX_FULL", c.rx_full}};
    for (const auto &p : all) names.insert(names.end(), p.second, p.first);
    std::string ctr;
    for (const auto &n : names) ctr += (ctr.empty() ? "" : ",") + n;
    if (!with_ctr) return items.empty() ? "-" : items.substr(1);
    return (items.empty() ? std::string() : items.substr(1) + " ") + "ctr=" + (ctr.empty() ? "-" : ctr);
}

/** Runs one function line; returns the result in the words of the file. */
std::string run(const std::string &fn, const Args &a, bool with_ctr) {
    if (fn == "can_fd_len") return std::to_string(tpp_isotp_fd_len(num(a, "n")));
    if (fn == "can_split") return can_split(a);
    if (fn == "can_shape") return can_shape(a);
    if (fn == "can_rx") return can_rx(a, with_ctr);
    if (fn == "can_fc_parse") return can_fc_parse(a);
    if (fn == "can_fc") {
        uint8_t o[3];
        tpp_isotp_fc_make(o, static_cast<uint8_t>(num(a, "bs")), static_cast<uint8_t>(num(a, "stmin")));
        return hex(o, 3);
    }
    if (fn == "can_id_fixed") return id8(tpp_isotp_id_fixed(num(a, "p"), num(a, "ta"), num(a, "sa")));
    if (fn == "can_id_pair") {
        return "tx=" + id8(tpp_isotp_id_fixed(num(a, "p"), num(a, "peer"), num(a, "own"))) + " rx=" + id8(tpp_isotp_id_fixed(num(a, "q"), num(a, "own"), num(a, "peer")));
    }
    if (fn == "can_id_accept") return tpp_isotp_id_accept(num(a, "own"), num(a, "peer"), static_cast<uint32_t>(std::strtoul(a.at("id").c_str(), nullptr, 16))) ? "yes" : "no";
    if (fn == "can_max_packet") return std::to_string(num(a, "u") - 4u);
    if (fn == "can_unit_size") return std::to_string(tpp_isotp_unit_size(num(a, "u"), num(a, "peer")));
    return "UNKNOWN FUNCTION";
}

/** The counters part of can_rx is a multiset: sort the names of both sides before comparing. */
std::string canon(std::string s) {
    const size_t at = s.find("ctr=");
    if (at == std::string::npos || s.size() == at + 5) return s;
    std::vector<std::string> v;
    std::stringstream ss(s.substr(at + 4));
    for (std::string n; std::getline(ss, n, ',');) v.push_back(n);
    std::sort(v.begin(), v.end());
    s.resize(at + 4);
    for (size_t i = 0; i < v.size(); i++) s += (i ? "," : "") + v[i];
    return s;
}

}  // namespace

int main(int argc, char **argv) {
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
        if (line.rfind("  can_", 0) != 0) continue;
        const size_t arrow = line.find(" -> ");
        std::stringstream head(line.substr(2, arrow - 2));
        std::string fn, tok;
        Args a;
        head >> fn;
        while (head >> tok) a[tok.substr(0, tok.find('='))] = tok.substr(tok.find('=') + 1);
        const std::string want = line.substr(arrow + 4);
        const std::string got = run(fn, a, want.find("ctr=") != std::string::npos);
        total[fn]++;
        if (canon(got) != canon(want)) {
            bad[fn]++;
            failed++;
            std::printf("FAIL %s: %s\n  want: %s\n  got:  %s\n", name.c_str(), line.substr(2, std::min<size_t>(arrow, 150) - 2).c_str(), want.c_str(), got.c_str());
        }
    }
    int lines = 0;
    for (const auto &p : total) lines += p.second;
    std::printf("can.linkvec: %d cases, %d function lines, %d failed\n", cases, lines, failed);
    return failed ? 1 : 0;
}
