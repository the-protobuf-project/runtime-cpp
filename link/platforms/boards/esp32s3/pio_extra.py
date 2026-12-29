# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
"""PlatformIO build script of the library tpp-link for framework espidf on platform espressif32 (the board esp32s3); named by build.extraScript in link/library.json.

NOT RUN: PlatformIO is not built or changed in the environment where this was written, so this file follows PlatformIO's documentation only.
What it does is what tpp_link/CMakeLists.txt does for ESP-IDF's own CMake: the include paths, the flavour of the OS port, the sockets port, the flag that tells
board_config.h that Kconfig is not read, and the Bluetooth port (NimBLE's when it has sources, else the stub). Switches of the board are build flags of the
project, for example  build_flags = -DCONFIG_TPP_LINK_UART2=1 -DCONFIG_TPP_LINK_UART1=0 -DCONFIG_TPP_LINK_ENTROPY_ASSERTED=1  (see board_config.h).
The C++ layer needs C++20: the project asks for it with  build_unflags = -std=gnu++11 -std=gnu++14 -std=gnu++17  and  build_flags = -std=gnu++20.
"""
import glob
import os

Import("env", "projenv")  # noqa: F821  (provided by SCons: the environment of this library, and the one of the project that uses it)

here = os.path.dirname(os.path.abspath(__file__)) if "__file__" in globals() else Dir(".").srcnode().abspath  # noqa: F821
link = os.path.abspath(os.path.join(here, "..", "..", ".."))  # link/
repo = os.path.dirname(link)  # runtime-cpp: the root of "link/drivers/..." includes

env.Append(
    CPPPATH=[repo, os.path.join(link, "include"), os.path.join(link, "src"), here],
    CPPDEFINES=[
        "TPP_OS_FREERTOS_IDF",
        "TPP_LINK_NO_KCONFIG",
        ("TPP_SOCKETS_H", '\\"link/platforms/stacks/sockets/lwip.h\\"'),
    ],
)

# What the application's own files include: "link/drivers/udp/udp.hpp" (from the repository root), "tpp/link.hpp" and "board.h".
projenv.Append(CPPPATH=[repo, os.path.join(link, "include"), here])  # noqa: F821

# One Bluetooth port per build: NimBLE's when it has sources, else the stub that answers UNSUPPORTED.
if glob.glob(os.path.join(link, "platforms", "stacks", "bluetooth", "nimble", "*.c")):
    env.Append(SRC_FILTER=["-<drivers/bluetooth/stub.c>"])
else:
    env.Append(SRC_FILTER=["+<drivers/bluetooth/stub.c>"])
