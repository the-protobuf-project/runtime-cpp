"""The vector files of @tpp_link//vectors that get a test each: one list, no glob.

The always-on parser test fails when a file of @tpp_link//vectors:vectors is missing here or in NOT_RUN, so a new file cannot be forgotten.
CMakeLists.txt in this folder reads the same lists.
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
    "streaming.linkvec",
]

# Files of @tpp_link//vectors that this package does not run and the parser does not read: they need protected sessions (Link security, spec.md section 10),
# which the core of this package does not have yet. The parser test knows them by this list; a file that is in neither list fails it.
NOT_RUN = [
    "security.linkvec",
    "security_streaming.linkvec",
]
