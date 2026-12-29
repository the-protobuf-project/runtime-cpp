<!-- SPDX-FileCopyrightText: 2026 The Protobuf Project authors -->
<!-- SPDX-License-Identifier: Apache-2.0 -->
# updates tests: what is here and how to run it

`bazelisk test //updates/...` runs everything (tests that need OpenSSL 3 say SKIPPED without the OpenSSL folder of `user.bazelrc`; docs/updates.md). The scenarios, the invariants (I1 to I10) and the power-cut suite are described in docs/updates/tests.md.

| Folder | What |
| --- | --- |
| `fake/` | The fake platform: flash, slot, boot (profiles ESP and MCUboot, and knobs for faulty platforms), store, crypto, the power cut. |
| `scen/` | The updater of the scenarios, the invariants, the thirteen scenarios, and the tests that run them: `core_test`, `powercut_test`, `loop_test`, `calls_test`, `offer_test`, `readback_test`, `bound_test`. |
| `rec/` | The recorder of the calls of the core to the platform. |
| `cpp/` | The C++ face against the C core. |

## The two mutants of the core

The power-cut suite must fail when the core is wrong in the two ways that matter most. Run each from the root of runtime-cpp: change one place of the core, run the suite, put the file back. `sed -i.orig` keeps the original as `FILE.orig`; `mv` puts it back (no git command is needed; a run that stops in the middle leaves the `.orig` file, to move back).

**Mutant 1: the boot mark before the SWITCHING record** (the order of states.md rows 9 to 11 swapped: a cut between the two leaves a trial pending that the journal does not know, and the attempt ends in a way that no cut explains).

```
sed -i.orig '/if (u_put(u, TPP_UPDATES_STATE_SWITCHING/i\
    (void)u->cfg.boot->mark_trial(u->cfg.boot->user, u->rec.slot);' updates/src/apply.c
bazelisk test //updates/tests/scen:powercut_test
mv updates/src/apply.c.orig updates/src/apply.c
```

Expected: `powercut_test: FAIL` in about two seconds, 132 invariant failures in a run of the report, with lines such as "an end that no cut explains" and "I4 bytes below the durable offset differ from the image".

**Mutant 2: row 3 of the restore table restarts and does not end the attempt** (states.md section 4, row 3: SWITCHING and no trial pending is ROLLED_BACK with NOT_SWITCHED; here the core asks for a restart again and again, which invariant I10 reports as a run that reaches its bound).

```
sed -i.orig '/row 3 \*\//{n;s/.*/        u->reboot_wait = 1u; u->reboot_at_ms = u_now(u);/;}' updates/src/start.c
bazelisk test //updates/tests/scen:powercut_test
mv updates/src/start.c.orig updates/src/start.c
```

Expected: `powercut_test: FAIL` in about a second; the suite stops after 100 failures and prints the first 20 (lines "the run reached its bound on steps or restarts: invariant I10" and "I10 restarts without end").

After each, `git status --short` must show no change of `updates/src`.

## The bounds of I10

`bound_test` keeps the proof that the bounds work without a change of the core: a bootloader that loses the mark (with an updater that offers again at every end) reaches the bound on the restarts the core asks for (8), and a platform that cannot restart reaches the bound on steps (20,000); both are reported as SCEN_STUCK, which every suite counts as invariant I10, and the test passes when that is reported. A bootloader that never reverts a trial does not loop with the present core (one restart, then the platform's own rule, states.md section 4, row 13): the test checks that it ends.
