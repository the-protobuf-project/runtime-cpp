# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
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
    "security.linkvec",
    "security_streaming.linkvec",
    "setup.linkvec",
    "stream.linkvec",
    "streaming.linkvec",
]

# Files of @tpp_link//vectors that this package does not run. None now: the cases that need protected sessions run with --//link:security=true and the host provider.
# The parser test knows them by this list; a file that is in neither list fails it.
NOT_RUN = []
