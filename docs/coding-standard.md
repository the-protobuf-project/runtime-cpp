<!--
SPDX-FileCopyrightText: 2026 The Protobuf Project authors
SPDX-License-Identifier: Apache-2.0
-->

# Coding standard, static analysis and coverage

This note answers #32: which coding standard the C and the C++ follow, which rules the code breaks today, how static analysis
runs, and how much of firmware's code the tests reach. The owner chose the standards and the tools on 30 December 2026.

## Why

Medical, industrial and safety work all ask for a stated coding standard, static analysis and measured test coverage. The
standards below were read on 30 December 2026. The IEC texts are sold, so what was read is the publisher's abstract on the IEC
webstore, not the standard itself.

| Standard | Publisher's page | What it asks of the code, from the abstract |
|---|---|---|
| IEC 62304:2006+AMD1:2015, medical device software: software life cycle processes | [webstore.iec.ch/en/publication/22794](https://webstore.iec.ch/en/publication/22794) | The life cycle of software that is a medical device or is in one |
| IEC 62443-4-1:2018, security for industrial automation and control systems: secure product development life cycle requirements | [webstore.iec.ch/en/publication/33615](https://webstore.iec.ch/en/publication/33615) | "Implementation, including coding guidelines", verification and validation |
| IEC 61508-3:2010, functional safety: software requirements | [webstore.iec.ch/en/publication/5517](https://webstore.iec.ch/en/publication/5517) | Techniques graded by integrity level (annexes A and B); support tools are in scope |

## The standards

| Code | Standard | Publisher's page, read 30 December 2026 | Checked by |
|---|---|---|---|
| C (link's core, the C of every member) | MISRA C:2025, the current edition of MISRA C | [misra.org.uk/publications](https://misra.org.uk/publications) | Cppcheck's MISRA addon |
| C++ (firmware's library, link's C++ layer) | SEI CERT C++ Coding Standard | [sei.cmu.edu: SEI CERT C and C++ Coding Standards](https://www.sei.cmu.edu/library/sei-cert-c-and-c-coding-standards/) | clang-tidy's `cert-*` checks |

**Why these two.** MISRA C is what assessors of IEC 61508 and IEC 62304 work most often expect for C, and Cppcheck's addon counts
it with a tool the repository already uses. For the C++, MISRA C++:2023 is the current MISRA edition, but no free tool checks it.
SEI CERT C++ is free to read, aims at security (IEC 62443-4-1), and clang-tidy already checks part of it on every pull request.
If a product needs MISRA C++:2023 later, a checker for it is a tool for the owner to choose, as any other.

**What the tools can and cannot say.** The MISRA rule texts are sold by MISRA; the repository holds none. Cppcheck's addon
reports the rule numbers of MISRA C:2012 with its amendments, so a report names a rule without its headline, and a rule that
MISRA C:2025 added is not checked until the addon has it. clang-tidy 23 checks 20 of the CERT C++ rules (`cert-con54-cpp`, `cert-ctr56-cpp`, `cert-dcl50-cpp`,
`cert-dcl51-cpp`, `cert-dcl54-cpp`, `cert-dcl58-cpp`, `cert-dcl59-cpp`, `cert-err09-cpp`, `cert-err52-cpp`, `cert-err58-cpp`,
`cert-err60-cpp`, `cert-err61-cpp`, `cert-mem57-cpp`, `cert-msc50-cpp`, `cert-msc51-cpp`, `cert-msc54-cpp`, `cert-oop11-cpp`,
`cert-oop54-cpp`, `cert-oop57-cpp`, `cert-oop58-cpp`) and 22 of CERT C; the other CERT rules are reviewed, not checked.

## The rules broken today

**MISRA C, link's core** (`link/src/tpp/link/core`, 52 files, Cppcheck 2.23 with `--addon=misra`): **29 rules, 1,306 findings.**
Link is measured, not edited: these are in [the-protobuf-project/link#37](https://github.com/the-protobuf-project/link/issues/37). By rule, with the count:

| Rule | Count | Rule | Count | Rule | Count | Rule | Count |
|---|---|---|---|---|---|---|---|
| 12.1 | 442 | 15.5 | 388 | 12.3 | 98 | 10.4 | 62 |
| 17.7 | 59 | 10.8 | 40 | 8.7 | 34 | 2.5 | 33 |
| 14.4 | 29 | 15.7 | 25 | 18.4 | 24 | 10.3 | 14 |
| 11.5 | 12 | 5.9 | 9 | 13.3 | 7 | 21.2 | 4 |
| 20.9 | 4 | 10.1 | 4 | 2.3 | 3 | 10.7 | 3 |
| 20.5 | 2 | 19.2 | 2 | 17.8 | 2 | 21.15 | 1 |
| 15.4 | 1 | 12.2 | 1 | 11.6 | 1 | 11.4 | 1 |
| 10.6 | 1 | | | | | | |

Two rules are most of it: 12.1 (the precedence of an operator made explicit with parentheses) and 15.5 (one exit at the end of a
function), an advisory rule that the core's early returns break by design. A deviation record for each rule, as MISRA
Compliance describes, is the next step for a product that claims MISRA C.

**MISRA C, firmware.** Firmware's C is the glue of ESP-IDF and Arduino (`firmware/hw/`, 15 files), which the tools here cannot
compile without those SDKs; the library is C++. Not measured.

**CERT C++, firmware and link.** 0 findings of the 20 checked rules: clang-tidy runs with warnings as errors over every target
of every member (the `clang-tidy` job of `checks.yml`), so a broken checked rule fails the pull request.

## Static analysis

| Tool | Over | Fails on |
|---|---|---|
| clang-tidy 23 (the pinned LLVM, `link/.clang-tidy`) | every C and C++ target of every member | any finding (warnings as errors) |
| Cppcheck 2 (`tools/check_cppcheck.sh`) | firmware's modules (`CPPCHECK_SOURCES` of `firmware/checks.conf`) | a finding above `firmware/cppcheck_baseline.conf` |

Cppcheck counts the findings in link's headers that firmware includes, and does not fail on them (link#37): on 30 December 2026, 20
findings (`noExplicitConstructor` 13, `uninitMemberVarNoCtor` 4, `unsignedLessThanZero`, `knownConditionTrueFalse` and
`constParameterCallback` 1 each). Firmware's own findings were 18: one was fixed (`Glow::begin` takes a `const Runner&`), and the 17 others,
which are deliberate or false, are suppressed in place, each with its reason in the comment above. The baseline is empty, so every new finding fails.

Locally: `brew install cppcheck`, then `tools/check_cppcheck.sh firmware`. CI installs it from Ubuntu's packages.

## Rules switched off, and why

**clang-tidy** (`link/.clang-tidy`, the one file of the repository):

| Check | Why it is off |
|---|---|
| `misc-include-cleaner` | It wants every transitive header spelled out, which is noise with the C library's headers. |
| `misc-non-private-member-variables-in-classes` | The structs of the C ABI have public fields on purpose. |
| `bugprone-easily-swappable-parameters` | The C APIs take (pointer, length) pairs everywhere. |
| `cert-err33-c` | It asks that every printf of test output be checked. |
| `bugprone-signed-bitwise` | A uint8_t or uint16_t becomes an int before every `&`, `\|` and `<<`, so packing bytes trips it everywhere; `-Wconversion` and UBSan find the shifts and conversions that lose something. |
| `clang-analyzer-security.insecureAPI.DeprecatedOrUnsafeBufferHandling` | It wants memcpy_s (C11 Annex K), which newlib, glibc and Apple's libc do not have. |

**Cppcheck** (`CPPCHECK_OFF` of `firmware/checks.conf`):

| Check | Why it is off |
|---|---|
| `useStlAlgorithm` | A plain loop over a fixed array is how the code is written (no heap, read on a small device); `std::any_of` is no safer. |
| `functionStatic` | A member function that reads no state stays a member: static would change the class's API. |
| `shadowFunction` | A parameter named after the getter that it sets (`level` for `level()`) is the naming rule of the classes. |

A finding suppressed in one place (`NOLINT`, `NOLINTBEGIN`, `cppcheck-suppress`) has its reason in the comment beside it.

## Coverage

Line and branch coverage of firmware's modules (`COVERAGE_DIRS` of `firmware/checks.conf`: not its tests, its fakes or `hw/`),
measured on 31 December 2026 over the tests that the `coverage` job runs: `//...` less `hw/` and the two tests tagged
`no_coverage` (they test the PWM math of `hw/esp-idf` and the simulated analog input, and the pinned llvm-cov finds no coverage
data in them), 61 tests:

| Module | Lines | Branches | Module | Lines | Branches |
|---|---|---|---|---|---|
| app | 98.5% | 85.6% | health | 95.1% | 88.9% |
| claim | 96.7% | 87.2% | parts | 85.4% | 94.0% |
| common | 100.0% | 100.0% | pins | 93.4% | 87.6% |
| core | 96.2% | 90.4% | settings | 97.5% | 90.3% |
| effects | 100.0% | 97.5% | store | 100.0% | 90.8% |
| transport | 98.0% | 80.6% | **total** | **95.7%** | **89.1%** |

With all 70 tests, `hw/`'s included, the total is 96.6% of lines and 89.2% of branches: `hw/`'s tests also reach `parts`.

The table is from Apple's clang on the computer. The pinned LLVM of CI, which is the measure, counts the same tests a little
lower: 94.29% of lines and 88.79% of branches (31 December 2026). The floors are CI's, rounded down (`COVERAGE_LINES` 94.2,
`COVERAGE_BRANCHES` 88.7): the `coverage` job of `checks.yml` fails under them. Raise them as tests are added; never lower them to pass. `crypto`
and `device` have no test that builds them, and `ctl` is a tool, so none counts yet.

Locally, on macOS (Apple's toolchain, which needs its own coverage map):

```sh
cd firmware
bazel coverage --experimental_use_llvm_covmap --experimental_generate_llvm_lcov --features=llvm_coverage_map_format \
  --combined_report=lcov --instrumentation_filter='^//(common|parts|health|pins|store|core|claim|settings|grant|effects|transport|app)[/:]' \
  --test_tag_filters=-no_coverage -- //... -//hw/...
cd .. && tools/check_coverage.sh firmware "$(cd firmware && bazel info output_path)/_coverage/_coverage_report.dat"
```
