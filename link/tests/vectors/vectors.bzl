"""The vector files of @tpp_link//vectors that get a test each: one list, no glob.

The always-on parser test fails when a file of @tpp_link//vectors:vectors is missing here, so a new file cannot be forgotten.
tests/vec/CMakeLists.txt reads the same list.
"""

VECTOR_FILES = [
    "bad_input.linkvec",
    "calls.linkvec",
    "crc_binding.linkvec",
    "examples.linkvec",
    "fragments.linkvec",
    "frame.linkvec",
    "handshake.linkvec",
    "reliability.linkvec",
    "scheduler.linkvec",
    "sequence.linkvec",
    "session.linkvec",
    "setup.linkvec",
    "stream.linkvec",
]
