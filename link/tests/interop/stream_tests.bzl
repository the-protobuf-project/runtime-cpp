"""The streaming tests of the interop orchestrator (docs/interop.md section 8.5): the C peer (c) and the Kotlin peer (k) in every pairing."""

load(":interop.bzl", "cross_test", "interop_test")

PAIRS = {
    "cc": ("c", "c"),
    "ck": ("c", "k"),
    "kc": ("k", "c"),
    "kk": ("k", "k"),
}

def stream_tests():
    """Declares the fault test, the scripted scenarios, the long runs and the trace equality of the streaming runs.

    The scripted scenarios and the long runs over the bad link (at least 10,000 items in each direction per seed: mild with window 4, reorder-heavy with
    windows 1 and 15, harsh with windows 15 and 2 and short calls, because a harsh link loses the session of a long call) run for every pairing of the C peer
    (c) and the Kotlin peer (k). The pairings with a k need the Kotlin peer (run_cross.sh). The equality tests run the same runs with a Kotlin peer on one
    side or both and require the trace of two C peers, byte for byte (every unit, every event line, every result code).
    """

    # A peer that reports a delivery twice must fail the streaming run too (the items are checked where they arrive).
    interop_test(
        name = "stream_fault_dup_delivery_test",
        size = "small",
        expect = "fail",
        fault = "dup-delivery",
        options = "--streams --items 500 --seeds 1 --profile mild",
    )
    for pair, kinds in PAIRS.items():
        cross_test(
            name = "stream_scenarios_%s_test" % pair,
            size = "small",
            a = kinds[0],
            b = kinds[1],
            options = "--scenario all",
        )
        cross_test(
            name = "stream_mild_%s_test" % pair,
            size = "medium",
            a = kinds[0],
            b = kinds[1],
            options = "--streams --seeds 2 --profile mild --stream-window 4",
        )
        cross_test(
            name = "stream_reorder_%s_test" % pair,
            size = "medium",
            a = kinds[0],
            b = kinds[1],
            options = "--streams --seeds 2 --profile reorder-heavy --stream-window 1,15",
        )
        cross_test(
            name = "stream_harsh_%s_test" % pair,
            size = "medium",
            a = kinds[0],
            b = kinds[1],
            options = "--streams --seeds 2 --profile harsh --stream-window 15,2 --call-items 60",
        )

        if pair != "cc":
            cross_test(
                name = "stream_equal_scenarios_%s_test" % pair,
                size = "small",
                a = kinds[0],
                b = kinds[1],
                mode = "equal",
                options = "--scenario all",
            )
            cross_test(
                name = "stream_equal_mild_%s_test" % pair,
                size = "medium",
                a = kinds[0],
                b = kinds[1],
                mode = "equal",
                options = "--streams --items 3000 --seeds 2 --profile mild",
            )
            cross_test(
                name = "stream_equal_harsh_%s_test" % pair,
                size = "medium",
                a = kinds[0],
                b = kinds[1],
                mode = "equal",
                options = "--streams --items 2000 --seeds 2 --profile harsh --call-items 80",
            )
