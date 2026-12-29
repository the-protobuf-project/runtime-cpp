# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
cmake_minimum_required(VERSION 3.16)
# A build test of the esp32s3 board: a project that uses the Link component the way a user would. These two lines are all it takes (before project()):
list(APPEND EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/../../tpp_link")
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(link_example_cpp)
