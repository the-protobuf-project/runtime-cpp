# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
"""The lockstep, real-time and fault tests of the interop orchestrator against two plain C peers (interop.bzl, scripts/run_interop.sh)."""

load(":interop.bzl", "interop_test")

def plain_tests():
    """Declares the lockstep runs (mild, harsh, the smallest unit), the real-time runs over UDP, and the faults the orchestrator must notice."""

    # Each test runs the orchestrator against C peers (interop.bzl, scripts/run_interop.sh).
    interop_test(
        name = "lockstep_mild_test",
        size = "small",
        options = "--seeds 3 --messages 2000 --profile mild --restarts 1",
    )

    interop_test(
        name = "lockstep_harsh_test",
        size = "medium",
        options = "--seeds 3 --messages 2000 --profile harsh --restarts 1",
    )

    interop_test(
        name = "lockstep_mtu24_test",
        size = "medium",
        options = "--seeds 3 --messages 2000 --profile harsh --mtu 24 --restarts 1",
    )

    # Real UDP on 127.0.0.1 in real time, C against C: "local" keeps these out of sandboxes that hide the loopback interface.
    interop_test(
        name = "udp_test",
        size = "medium",
        options = "--udp --seeds 1 --messages 500 --profile mild",
        tags = ["local"],
    )

    # One peer killed (SIGKILL) and started again with a new SEED, half way through the traffic.
    interop_test(
        name = "udp_restart_test",
        size = "medium",
        options = "--udp --seeds 1 --messages 500 --profile mild --restarts 1",
        tags = ["local"],
    )

    # The smallest unit: 20-byte packets, every message fragmented.
    interop_test(
        name = "udp_mtu24_test",
        size = "medium",
        options = "--udp --seeds 1 --messages 500 --profile mild --mtu 24",
        tags = ["local"],
    )

    # A peer that reports one delivery twice, or never reports a done line: the orchestrator must fail and print the replay command.
    interop_test(
        name = "fault_dup_delivery_test",
        size = "small",
        expect = "fail",
        fault = "dup-delivery",
        options = "--seeds 1 --messages 300 --profile mild",
    )

    interop_test(
        name = "fault_drop_done_test",
        size = "small",
        expect = "fail",
        fault = "drop-done",
        options = "--seeds 1 --messages 300 --profile mild",
    )

    # A peer that reports a delivery twice, or never reports a done line, in real time: the run must fail all the same (the bound is short, so it does not wait a minute).
    interop_test(
        name = "udp_fault_dup_delivery_test",
        size = "small",
        expect = "fail",
        fault = "dup-delivery",
        options = "--udp --seeds 1 --messages 300 --profile mild",
        tags = ["local"],
    )

    interop_test(
        name = "udp_fault_drop_done_test",
        size = "small",
        expect = "fail",
        fault = "drop-done",
        options = "--udp --seeds 1 --messages 300 --profile mild --bound 10000",
        tags = ["local"],
    )
