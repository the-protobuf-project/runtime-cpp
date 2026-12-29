# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The Link runtime as a Zephyr library (api.md section 7.1; the module is named in zephyr/module.yml and its options are in Kconfig): the C core, the conn layer,
# the hand-over queue and the OS port of Zephyr for every board; on a board that has a folder of its own also its drivers, stack ports and board.h. The board of
# Link is picked by the board of Zephyr (CONFIG_TPP_LINK_BOARD_*). Include paths are global (zephyr_include_directories): the application includes
# "tpp/link.hpp" and "board.h" as the drivers do. The warnings of the repository are errors on our sources only, never on Zephyr's or the application's.
if(CONFIG_TPP_LINK)
get_filename_component(tpp_root "${CMAKE_CURRENT_LIST_DIR}/../../.." ABSOLUTE) # the repository: runtime-cpp
set(tpp_link_dir "${tpp_root}/link")
set(tpp_platforms "${tpp_link_dir}/platforms")
set(tpp_strict -Wall -Wextra -Wconversion -Wshadow -Werror)

# Zephyr's headers do not pass -Wconversion: the include directories that Zephyr has set so far are repeated as -isystem on our sources (a directory given as both
# -I and -isystem is a system directory), so that the warnings are those of our code. tpp_link_strict(<files>) gives a source of the application the same.
get_property(tpp_zinc TARGET zephyr_interface PROPERTY INTERFACE_INCLUDE_DIRECTORIES)
set(tpp_system)
foreach(dir IN LISTS tpp_zinc)
  list(APPEND tpp_system -isystem "${dir}")
endforeach()
set_property(GLOBAL PROPERTY TPP_LINK_STRICT_OPTIONS "${tpp_strict};${tpp_system}")
function(tpp_link_strict)
  get_property(opts GLOBAL PROPERTY TPP_LINK_STRICT_OPTIONS)
  set_source_files_properties(${ARGN} PROPERTIES COMPILE_OPTIONS "${opts}")
endfunction()

file(GLOB_RECURSE tpp_core_srcs CONFIGURE_DEPENDS "${tpp_link_dir}/src/tpp/*.c")
# No Zephyr header is included by these: they are held to -Wpedantic as well.
set(tpp_portable_srcs ${tpp_core_srcs} "${tpp_link_dir}/hub/hub.c" "${tpp_link_dir}/drivers/conn/conn.c" "${tpp_link_dir}/drivers/conn/hooks.c" "${tpp_link_dir}/drivers/conn/step.c"
    "${tpp_link_dir}/drivers/shared/pump.c" "${tpp_link_dir}/drivers/shared/handover.c")
# What reaches a Zephyr header.
set(tpp_zephyr_srcs "${tpp_platforms}/os/zephyr/os.c")
set(tpp_board_dirs)

if(CONFIG_TPP_LINK_BOARD_NRF52840DK)
  include("${tpp_platforms}/boards/nrf52840dk/zephyr.cmake") # adds to tpp_portable_srcs, tpp_zephyr_srcs and tpp_board_dirs
endif()

# For a test of the OS port: -DTPP_LINK_OS_SOURCE=<file> builds that file in place of os/zephyr/os.c.
if(TPP_LINK_OS_SOURCE)
  list(REMOVE_ITEM tpp_zephyr_srcs "${tpp_platforms}/os/zephyr/os.c")
  list(APPEND tpp_zephyr_srcs "${TPP_LINK_OS_SOURCE}")
endif()

zephyr_library_named(tpp_link)
zephyr_library_sources(${tpp_portable_srcs} ${tpp_zephyr_srcs})
set_source_files_properties(${tpp_portable_srcs} PROPERTIES COMPILE_OPTIONS "${tpp_strict};-Wpedantic")
tpp_link_strict(${tpp_zephyr_srcs})
# The repository's root ("link/platforms/os/os.h"), the public headers of the core ("tpp/link.hpp"), its private ones, and the board's board.h.
zephyr_include_directories("${tpp_root}" "${tpp_link_dir}/include" ${tpp_board_dirs})
zephyr_library_include_directories("${tpp_link_dir}/src")

# The core's options change the layout of the state that the C++ layer sizes at compile time, so every user sees the same values.
foreach(opt COUNTERS CALLS STREAM STREAMING)
  if(CONFIG_TPP_LINK_${opt})
    zephyr_compile_definitions(TPP_LINK_${opt}=1)
  else()
    zephyr_compile_definitions(TPP_LINK_${opt}=0)
  endif()
endforeach()
endif()
