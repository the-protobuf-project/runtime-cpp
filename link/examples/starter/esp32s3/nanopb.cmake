# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# nanopb for the starter's two ESP-IDF projects (this folder's and cpp/esp32s3's), included by their CMakeLists.txt before project().
# nanopb (zlib licence, https://github.com/nanopb/nanopb, 0.4.9.3 tested) is not part of this repository and is never downloaded: the folder that holds pb.h and pb_encode.c is
# given by TPP_NANOPB_DIR, a CMake variable (idf.py -DTPP_NANOPB_DIR=/path/to/nanopb build) or the environment variable of the same name. The nanopb adapter (link/adapters/nanopb)
# is a component of ESP-IDF that compiles the three files of the library (pb_common.c, pb_encode.c, pb_decode.c); this file adds it, and starter_nanopb_copies() copies the
# messages that nanopb's generator wrote (golden/starter_nanopb, a copy of the starter) under their real names into the build directory, where the projects compile them.
if(NOT TPP_NANOPB_DIR AND DEFINED ENV{TPP_NANOPB_DIR})
    set(TPP_NANOPB_DIR "$ENV{TPP_NANOPB_DIR}")
endif()
if(NOT TPP_NANOPB_DIR OR NOT EXISTS "${TPP_NANOPB_DIR}/pb_encode.c")
    message(FATAL_ERROR "starter: no nanopb folder. Set TPP_NANOPB_DIR to a checkout of nanopb 0.4 (the folder that holds pb.h and pb_encode.c; zlib licence, \
https://github.com/nanopb/nanopb; it is never downloaded): idf.py -DTPP_NANOPB_DIR=/path/to/nanopb build, or the environment variable TPP_NANOPB_DIR. Now: '${TPP_NANOPB_DIR}'")
endif()
set(ENV{TPP_NANOPB_DIR} "${TPP_NANOPB_DIR}") # the component of the adapter reads the variable, also when ESP-IDF scans the components before project()
list(APPEND EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/../../../adapters/nanopb")

# starter_nanopb_copies(STARTER_DIRECTORY): the copies of nanopb's files for thermo.proto and duration.proto, as starter_gen/PATH of the build directory.
function(starter_nanopb_copies starter_dir)
    foreach(file acme/thermo/v1/thermo.pb.c acme/thermo/v1/thermo.pb.h google/protobuf/duration.pb.c google/protobuf/duration.pb.h)
        configure_file("${starter_dir}/golden/starter_nanopb/${file}.golden" "${CMAKE_BINARY_DIR}/starter_gen/${file}" COPYONLY) # re-runs CMake when a copy changes
    endforeach()
endfunction()
