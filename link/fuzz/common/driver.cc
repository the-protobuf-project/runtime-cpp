// SPDX-FileCopyrightText: 2026 The Protobuf Project authors
// SPDX-License-Identifier: Apache-2.0

/** @file link/fuzz/common/driver.cc
 * Standalone driver for the fuzz targets, built with the host compiler and no libFuzzer.
 * It calls the same LLVMFuzzerTestOneInput entry point that libFuzzer calls, with seeded
 * pseudo-random inputs (lengths 0..300) and with mutations of the worked examples of
 * spec.md section 16, for a number of seconds or iterations.
 *
 * THIS IS A WEAKER SUBSTITUTE FOR libFuzzer. It has no coverage feedback, no corpus
 * growth, no minimization and no dictionary: it finds shallow bugs and regressions on a
 * machine without libFuzzer (run it under --config=asan and --config=ubsan), and it does
 * not replace the coverage-guided runs of CI (bazelisk run --config=fuzz
 * //fuzz:packet_fuzz_run).
 *
 * Usage: driver [--seed=N] [--seconds=S] [--iterations=N] [--hex=BYTES]
 * [--write-corpus=DIR] It prints the seed and the iteration count, and on a failure the
 * input in hex (also after a sanitizer report or a crash).
 * --hex runs one input (to replay a failure); --write-corpus writes the seed corpus of
 * this target as files; with neither
 * --seconds nor --iterations it runs 10000 iterations. Built with TPP_FUZZ_STREAM it
 * drives the stream target, with TPP_FUZZ_REASSEMBLY the reassembly target (random bytes
 * and mutated seeds are inputs of that target too), else the packet one.
 * @ingroup link_fuzz */
#include <chrono>
#include <dlfcn.h>

#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "link/fuzz/common/inputs.h"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size);

namespace {

#if defined(TPP_FUZZ_STREAM)
constexpr tpp_fuzz::Target kTarget = tpp_fuzz::Target::kStream;
constexpr const char* kName = "stream";
#elif defined(TPP_FUZZ_REASSEMBLY)
constexpr tpp_fuzz::Target kTarget = tpp_fuzz::Target::kReassembly;
constexpr const char* kName = "reassembly";
#else
constexpr tpp_fuzz::Target kTarget = tpp_fuzz::Target::kPacket;
constexpr const char* kName = "packet";
#endif

const tpp_fuzz::Bytes* g_input = nullptr;  // the input being run, for the failure report
unsigned long long g_seed = 0, g_iteration = 0;

/** Prints the seed, the iteration and the input of the failure, once. Not
 * async-signal-safe: the process is dying anyway. */
void ReportFailure() {
  static bool reported = false;
  if (reported || g_input == nullptr) {
    return;
  }
  reported = true;
  std::fprintf(stderr,
               "FAILURE target=%s seed=%llu iteration=%llu length=%zu\ninput (hex): %s\n",
               kName, g_seed, g_iteration, g_input->size(),
               tpp_fuzz::ToHex(g_input->data(), g_input->size()).c_str());
  std::fflush(stderr);
}

/// A crash signal: prints the input that caused it, then dies with the same signal.
void OnSignal(int sig) {
  ReportFailure();
  std::signal(sig, SIG_DFL);  // the default action: the process dies with the signal,
                              // core dump as configured
  std::raise(sig);
}

/** A sanitizer report ends the process through its death callback; the signals cover a
 * plain abort (a failed invariant) or crash. */
void InstallReporters() {
  // The sanitizer runtimes (ASan, UBSan) export this function; without one, dlsym finds
  // nothing. No link-time reference, so that the same binary links with and without a
  // sanitizer (a weak undefined symbol does not link on macOS).
  using SetDeathCallback = void (*)(void (*)(void));
  void* symbol = dlsym(RTLD_DEFAULT, "__sanitizer_set_death_callback");
  if (symbol != nullptr) {
    reinterpret_cast<SetDeathCallback>(symbol)(ReportFailure);
    std::signal(SIGABRT, OnSignal);
    return;
  }
  for (const int sig : {SIGABRT, SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGTRAP}) {
    std::signal(sig, OnSignal);
  }
}

/// Runs one input through the fuzz target, keeping it for the failure report.
void Run(const tpp_fuzz::Bytes& input) {
  g_input = &input;
  LLVMFuzzerTestOneInput(input.data(), input.size());
  g_input = nullptr;  // the input is about to go out of scope
}

/// Reads the argument "name=N" into *out; false when arg is another argument.
bool Number(const char* arg, const char* name, unsigned long long* out) {
  const std::size_t n = std::strlen(name);
  if (std::strncmp(arg, name, n) != 0 || arg[n] != '=') {
    return false;
  }
  *out = std::strtoull(arg + n + 1, nullptr, 0);
  return true;
}

/// Writes the seed corpus of the target into dir, one file per input; 0 when all were
/// written.
int WriteCorpus(const std::string& dir) {
  for (const auto& [name, bytes] : tpp_fuzz::SeedCorpus(kTarget)) {
    std::string path = dir;
    path.append("/").append(name).append(".bin");
    std::FILE* f = std::fopen(path.c_str(), "wb");
    const bool written =
        f != nullptr && std::fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size();
    if (f == nullptr || std::fclose(f) != 0 || !written) {
      std::fprintf(stderr, "cannot write %s\n", path.c_str());
      return 2;
    }
  }
  return 0;
}

}  // namespace

/// Runs the seeds, then random and mutated inputs, for the iterations or seconds asked;
/// or runs one --hex input, or writes the corpus.
int main(int argc, char* const* argv) {
  unsigned long long seed = static_cast<unsigned long long>(
      std::chrono::system_clock::now().time_since_epoch().count());
  unsigned long long seconds = 0, iterations = 0;
  InstallReporters();
  for (int i = 1; i < argc; ++i) {
    if (Number(argv[i], "--seed", &seed) || Number(argv[i], "--seconds", &seconds) ||
        Number(argv[i], "--iterations", &iterations)) {
      continue;
    }
    if (std::strncmp(argv[i], "--hex=", 6) == 0) {
      const tpp_fuzz::Bytes input = tpp_fuzz::FromHex(argv[i] + 6);
      Run(input);
      std::printf("%s: the input of %zu bytes passed\n", kName, input.size());
      return 0;
    }
    if (std::strncmp(argv[i], "--write-corpus=", 15) == 0) {
      return WriteCorpus(argv[i] + 15);
    }
    std::fprintf(stderr,
                 "usage: %s [--seed=N] [--seconds=S] [--iterations=N] [--hex=BYTES] "
                 "[--write-corpus=DIR]\n",
                 argv[0]);
    return 2;
  }
  if (seconds == 0 && iterations == 0) {
    iterations = 10000;
  }
  g_seed = seed;
  std::vector<tpp_fuzz::Bytes> corpus;
  for (const auto& entry : tpp_fuzz::SeedCorpus(kTarget)) {
    corpus.push_back(entry.second);
  }
  tpp_fuzz::Rng rng(seed);
  std::printf("driver target=%s seed=%llu seconds=%llu iterations=%llu (0 = no limit)\n",
              kName, seed, seconds, iterations);
  std::fflush(stdout);
  const auto start = std::chrono::steady_clock::now();
  unsigned long long done = 0;
  for (; iterations == 0 || done < iterations; ++done) {
    if ((done & 255u) == 0 && seconds != 0 &&
        std::chrono::steady_clock::now() - start >=
            std::chrono::seconds(static_cast<long long>(seconds))) {
      break;
    }
    g_iteration = done;
    const bool seeded = done < corpus.size();  // every example once, as it is
    const tpp_fuzz::Bytes input =
        seeded ? corpus[done]
               : (rng.Below(5) < 2 ? tpp_fuzz::RandomInput(rng, kTarget)
                                   : tpp_fuzz::Mutate(rng, corpus));
    Run(input);
  }
  const double took =
      std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
  std::printf("driver target=%s seed=%llu iterations=%llu seconds=%.1f: no failure\n",
              kName, seed, done, took);
  return 0;
}
