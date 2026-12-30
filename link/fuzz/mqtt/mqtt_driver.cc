// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/fuzz/mqtt/mqtt_driver.cc
 * Standalone driver of the MQTT 5 codec target, built with the host compiler and no
 * libFuzzer: it replays every file of a corpus folder, then runs seeded mutations of the
 * seeds and of the corpus (flips, cuts, insertions, overwrites). A weaker substitute for
 * libFuzzer (no coverage feedback); run it under --config=asan and --config=ubsan. Usage:
 * mqtt_driver [--corpus=DIR] [--seed=N] [--iterations=N] [--hex=BYTES]
 * [--write-corpus=DIR]. On a failure the input is printed in hex.
 * @ingroup link_fuzz */
#include <dirent.h>

#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <random>
#include <string>

#include "link/fuzz/mqtt/mqtt_check.h"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size);

namespace {

const tpp_fuzz::Bytes* g_input = nullptr;

/// A crash signal: prints the input that caused it, then dies with the same signal.
void Report(int sig) {
  if (g_input != nullptr) {
    std::fprintf(stderr, "FAILURE (signal %d), input (hex): %s\n", sig,
                 tpp_fuzz::ToHex(g_input->data(), g_input->size()).c_str());
  }
  std::signal(sig, SIG_DFL);
  std::raise(sig);
}

/// Runs one input through the fuzz target, keeping it for Report.
void Run(const tpp_fuzz::Bytes& in) {
  g_input = &in;
  LLVMFuzzerTestOneInput(in.data(), in.size());
  g_input = nullptr;
}

/// A mutation of b: one to four random flips, overwrites, inserts, erases or truncations.
tpp_fuzz::Bytes Mutate(tpp_fuzz::Bytes b, std::mt19937_64* rng) {
  const auto pick = [&](std::size_t n) {
    return n == 0 ? 0 : static_cast<std::size_t>((*rng)() % n);
  };
  for (int rounds = 1 + static_cast<int>(pick(4)); rounds > 0; rounds--) {
    switch (pick(5)) {
      case 0:
        if (!b.empty()) {
          b[pick(b.size())] ^= static_cast<std::uint8_t>(1u << pick(8));
        }
        break;
      case 1:
        if (!b.empty()) {
          b[pick(b.size())] = static_cast<std::uint8_t>((*rng)());
        }
        break;
      case 2:
        if (!b.empty()) {
          b.resize(pick(b.size() + 1));
        }
        break;
      case 3:
        b.insert(b.begin() + static_cast<long>(pick(b.size() + 1)),
                 static_cast<std::uint8_t>((*rng)()));
        break;
      default:
        if (b.size() > 1) {
          b.erase(b.begin() + static_cast<long>(pick(b.size())));
        }
        break;
    }
  }
  return b;
}

}  // namespace

/// Runs the seeds, the corpus files and then mutations of them; or runs one --hex input,
/// or writes the corpus.
int main(int argc, char* const* argv) {
  unsigned long long seed = 1, iterations = 10000;
  std::string corpus;
  for (const int sig : {SIGABRT, SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGTRAP}) {
    std::signal(sig, Report);
  }
  std::vector<tpp_fuzz::Bytes> pool;
  for (const auto& [name, bytes] : tpp_fuzz::MqttSeeds()) {
    pool.push_back(bytes);
  }
  for (int i = 1; i < argc; i++) {
    const std::string a = argv[i];
    if (a.rfind("--seed=", 0) == 0) {
      seed = std::strtoull(a.c_str() + 7, nullptr, 0);
    } else if (a.rfind("--iterations=", 0) == 0) {
      iterations = std::strtoull(a.c_str() + 13, nullptr, 0);
    } else if (a.rfind("--corpus=", 0) == 0) {
      corpus = a.substr(9);
    } else if (a.rfind("--hex=", 0) == 0) {
      Run(tpp_fuzz::FromHex(a.c_str() + 6));
      std::printf("mqtt: the input passed\n");
      return 0;
    } else if (a.rfind("--write-corpus=", 0) == 0) {
      for (const auto& [name, bytes] : tpp_fuzz::MqttSeeds()) {
        std::ofstream f(a.substr(15) + "/" + name + ".bin", std::ios::binary);
        f.write(reinterpret_cast<const char*>(bytes.data()),
                static_cast<std::streamsize>(bytes.size()));
        if (!f) {
          return 2;
        }
      }
      return 0;
    } else {
      std::fprintf(stderr,
                   "usage: mqtt_driver [--corpus=DIR] [--seed=N] [--iterations=N] "
                   "[--hex=BYTES] [--write-corpus=DIR]\n");
      return 2;
    }
  }
  unsigned files = 0;
  if (DIR* d = corpus.empty() ? nullptr : opendir(corpus.c_str())) {
    while (const dirent* e = readdir(d)) {
      if (e->d_name[0] == '.') {
        continue;
      }
      std::ifstream f(corpus + "/" + e->d_name, std::ios::binary);
      pool.emplace_back(std::istreambuf_iterator<char>(f),
                        std::istreambuf_iterator<char>());
      Run(pool.back());
      files++;
    }
    closedir(d);
  }
  for (const auto& b : pool) {
    Run(b);
  }
  std::mt19937_64 rng(seed);
  for (unsigned long long i = 0; i < iterations; i++) {
    Run(Mutate(pool[rng() % pool.size()], &rng));
  }
  std::printf(
      "mqtt: %u corpus files, %zu inputs in the pool, %llu mutations (seed %llu), no "
      "failure\n",
      files, pool.size(), iterations, seed);
  return 0;
}
