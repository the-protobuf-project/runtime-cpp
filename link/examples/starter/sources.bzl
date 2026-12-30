# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
"""The source lists of the C device and the C host of the starter (BUILD.bazel). esp32s3/main/CMakeLists.txt lists the device's .c files too: change both."""

# The portable device: the ring, the publishing, ConfigureReporting (device.c) and the steps of ReplayReadings (device_replay.c).
DEVICE_SRCS = [
    "codecs.h",
    "device.c",
    "device_replay.c",
    "device_replay.h",
    "duration.h",
]

# The host of the computer test: the link and the service (host_link.c), the phases (host_phases.c, host_replays.c), the case bounds and the loop.
HOST_SRCS = [
    "codecs.h",
    "duration.h",
    "host.h",
    "host_bounds.c",
    "host_link.c",
    "host_phases.c",
    "host_replays.c",
    "host_test.c",
]
