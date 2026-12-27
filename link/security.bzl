"""The library of Link's own protection (spec.md sections 3.7 and 10, docs/security.md), kept out of BUILD.bazel so that it stays under 200 lines."""

load("//tools/bazel:defs.bzl", "tpp_c_library")
load(":sources.bzl", "LINK_SECURITY_HDRS", "LINK_SECURITY_SRCS")

def tpp_security_library(name, deps):
    """The Noise handshake object, the SECURE messages, the SEALED packet and the replay window. Every file is empty unless --//link:security=true is set (options.bzl).

    Args:
        name: Target name.
        deps: The libraries it depends on (events, headers, state, and the data layer for the handshake).
    """
    tpp_c_library(
        name = name,
        srcs = LINK_SECURITY_SRCS,
        hdrs = LINK_SECURITY_HDRS,
        deps = deps,
    )
