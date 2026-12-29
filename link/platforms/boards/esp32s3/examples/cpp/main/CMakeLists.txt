# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The one component of this project: the application, which asks for the Link component by name (tpp_link, found through EXTRA_COMPONENT_DIRS).
idf_component_register(SRCS "main.cpp" REQUIRES tpp_link freertos)
# The warnings of the repository, as errors, on our file; no RTTI (ESP-IDF leaves it on by default), as the C++ layer is written for.
set_source_files_properties("main.cpp" PROPERTIES COMPILE_OPTIONS "-Wall;-Wextra;-Wconversion;-Wshadow;-Werror;-fno-rtti")
