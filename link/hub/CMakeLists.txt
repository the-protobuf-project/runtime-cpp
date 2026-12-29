# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
# The hub of tpp/link_hub.h (generator.md section 12.13.3 of the link repository): several generated services on one link. Not part of the core, so it has a library of its
# own, tpp::link_hub; it calls no function of the core and needs tpp_link_state only for the options of the build. Added from link/CMakeLists.txt, which defines tpp_core_group.
tpp_core_group(tpp_link_hub SOURCES hub.c DEPS tpp_link_state)
add_library(tpp::link_hub ALIAS tpp_link_hub)
