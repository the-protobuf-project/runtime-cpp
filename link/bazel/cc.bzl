# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
"""cc_library, cc_binary and cc_test of rules_cc, with the include paths of the repository in every Bazel module.

The sources include each other by their path in the repository: #include "link/drivers/udp/connect.h". Each member is a Bazel module of its own
(tpp_runtime_cc.link, .updates, .firmware) whose root is its folder, where that header is drivers/udp/connect.h. These rules give the headers of a
target that path again, with include_prefix (the folder of the member, then the package), so a file compiles the same in the repository, in a member
and in a project that depends on it. A header that a target keeps to itself (in srcs) gets it from a library of its own, which only that target sees.
Load them from here, not from rules_cc.
"""

load("@rules_cc//cc:defs.bzl", _cc_binary = "cc_binary", _cc_library = "cc_library", _cc_test = "cc_test")

# The prefix of the Bazel modules of the members: the rest of the name is the folder of the member.
_MODULE_PREFIX = "tpp_runtime_cc."

# The extensions of a header.
_HEADERS = (".h", ".hpp", ".hh", ".inc")

def _prefix():
    """The path of the package in the repository: the member's folder (when the module is one member) and the package. @return the path, or "" at the root"""
    pkg = native.package_name()
    mod = native.module_name() or ""
    member = mod[len(_MODULE_PREFIX):] if mod.startswith(_MODULE_PREFIX) else ""
    return "/".join([p for p in [member, pkg] if p])

def _private_headers(name, kwargs, prefix, testonly):
    """The headers in srcs, as a library that gives them their path. @param name the target @param kwargs its attributes @param prefix the path @param testonly whether only tests may see it (as every test) @return the label, or None"""
    srcs = kwargs.get("srcs", [])
    if type(srcs) != "list":
        return None
    copts = kwargs.get("copts", [])
    own_paths = type(copts) == "list" and [c for c in copts if c.startswith("-I")]  # a target that finds its headers by -I (the Arduino rigs)
    for s in srcs:
        if s.endswith(_HEADERS) and s.startswith(("//", "@")) and not own_paths:
            fail("{}: the header {} of another package would not get its path in the repository; depend on a library that has it in hdrs".format(name, s))
    hdrs = [s.removeprefix(":") for s in srcs if s.endswith(_HEADERS) and not s.startswith(("//", "@"))]
    if not hdrs:
        return None
    _cc_library(
        name = name + "_private_hdrs",
        hdrs = hdrs,
        include_prefix = prefix,
        deps = kwargs.get("deps", []) + kwargs.get("implementation_deps", []),
        testonly = testonly or kwargs.get("testonly", False),
        target_compatible_with = kwargs.get("target_compatible_with", []),
        visibility = ["//visibility:private"],
    )
    return ":" + name + "_private_hdrs"

def _paths(name, kwargs, dep_attr, testonly = False):
    """Sets include_prefix, and adds the library of the private headers to dep_attr. @param name the target @param kwargs its attributes @param dep_attr where the library goes @param testonly whether the target is a test"""
    if "include_prefix" in kwargs or "strip_include_prefix" in kwargs:
        return
    prefix = _prefix()
    if not prefix:
        return
    if dep_attr == "implementation_deps":
        kwargs["include_prefix"] = prefix
    private = _private_headers(name, kwargs, prefix, testonly)
    if private:
        kwargs[dep_attr] = kwargs.get(dep_attr, []) + [private]

def cc_library(name, **kwargs):
    """rules_cc's cc_library, with the headers at their path in the repository.

    Args:
        name: the target
        **kwargs: passed to cc_library
    """
    _paths(name, kwargs, "implementation_deps")
    _cc_library(name = name, **kwargs)

def cc_binary(name, **kwargs):
    """rules_cc's cc_binary, with its own headers at their path in the repository.

    Args:
        name: the target
        **kwargs: passed to cc_binary
    """
    _paths(name, kwargs, "deps")
    _cc_binary(name = name, **kwargs)

def cc_test(name, **kwargs):
    """rules_cc's cc_test, with its own headers at their path in the repository.

    Args:
        name: the target
        **kwargs: passed to cc_test
    """
    _paths(name, kwargs, "deps", testonly = True)
    _cc_test(name = name, **kwargs)
