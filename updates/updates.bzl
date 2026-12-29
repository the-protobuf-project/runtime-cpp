# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
"""The service glue and the host of the updates capability, built against the generated files of the application's own run.

The glue (updates/service) and the host (updates/host) include the generated service of Updates (tpp/updates/v1/updates.service.h) and the table (link.table.h) and call their functions, so
they are compiled for the run that wrote those files. A product whose service shares a link with Updates generates both in ONE run (one link.lock): the ids of Updates are then not 32
to 41 and its channels are the product's, and the library must be built against that run. These two macros do that; the targets //updates/service and //updates/host are the same macros
applied to the updates-only run of //updates/golden. The library holds no generated symbol of its own: the application supplies link_table, the generated service and the messages.
"""

load("@rules_cc//cc:defs.bzl", "cc_library")
load("//updates:opts.bzl", "MACHINE_OPTS", "OWN_OPTS")

def _library(name, sources, generated, table, **kwargs):
    cc_library(
        name = name,
        srcs = [sources],
        conlyopts = OWN_OPTS,
        copts = MACHINE_OPTS,
        deps = [
            generated,
            table,
            "//link/adapters/nanopb:adapter",
            "//link/hub",
            "//updates",
            "//updates/golden:codecs",
        ],
        **kwargs,
    )

def tpp_updates_service(name, generated, table, **kwargs):
    """The device-side glue (tpp/updates/service.h) built against the files of an application's run.

    Args:
        name: Target name.
        generated: A cc_library with the generated tpp/updates/v1/updates.service.{h,c} of role device (and, with a product service, the files of that service), the nanopb messages and the Link libraries.
        table: A cc_library with the generated link.table.{h,c} of the same run: the one table of the hub.
        **kwargs: Passed to cc_library (visibility, target_compatible_with).
    """
    _library(name, "//updates/service:sources", generated, table, **kwargs)

def tpp_updates_host(name, generated, table, **kwargs):
    """The host (tpp/updates/host.h, run.h) built against the files of an application's run.

    Args:
        name: Target name.
        generated: A cc_library with the generated tpp/updates/v1/updates.service.{h,c} of role host, the nanopb messages and the Link libraries.
        table: A cc_library with the generated link.table.{h,c} of the same run.
        **kwargs: Passed to cc_library (visibility, target_compatible_with).
    """
    _library(name, "//updates/host:sources", generated, table, **kwargs)
