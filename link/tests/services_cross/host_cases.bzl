# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
"""The reverse pairing of the cross test: a C host of the generated files of role=host, against the Kotlin device of runtime-kotlin (README.md)."""

load("//bazel:cc.bzl", "cc_binary")
load("//bazel:defs.bzl", "tpp_c_library")
load("//bazel:language.bzl", "C_OPTS")
load(":cases.bzl", "mixed_case", "thermo_variant")

def host_cases(name):
    """The C host of each case and its two tests (CASE_golden_test and CASE_mixed_test), in the package of the BUILD file that calls it.

    Args:
        name: The name of the group, for tooling; the targets keep the names of their cases (one_package_host, two_packages_host).
    """

    # The reverse pairing: a C host (the files that protoc-gen-link writes for role=host) against the Kotlin device of runtime-kotlin.
    mixed_case(
        name = "one_package_host",
        c_side = "host",
        case = "two_services_one_package",
        files = [
            "acme/thermo/v1/Device.service.c",
            "acme/thermo/v1/Device.service.h",
            "acme/thermo/v1/Thermometer.service.c",
            "acme/thermo/v1/Thermometer.service.h",
            "link.table.c",
            "link.table.h",
        ],
        jar = "device_one_deploy.jar",
        members = [
            "topic=acme.thermo.v1.Thermometer.PublishReading",
            "call=acme.thermo.v1.Thermometer.ConfigureReporting",
            "call=acme.thermo.v1.Thermometer.ReplayReadings",
            "call=acme.thermo.v1.Device.ReportUptime",
        ],
        names = 4,
        payload_headers = [
            "src/acme/thermo/v1/device.pb.h",
            "src/acme/thermo/v1/thermo.pb.h",
        ],
        plugin_case = "two_services_one_package_host",
        program = ":host_one",
    )

    tpp_c_library(
        name = "thermo_host",
        testonly = True,
        srcs = [
            "src/thermo_host.c",
            "src/thermo_host_calls.c",
            "src/thermo_host_calls.h",
        ],
        hdrs = ["src/thermo_host.h"],
        includes = ["src"],
        deps = [
            ":host_run",
            ":one_package_host_generated",
            "//platforms:os",
        ],
    )

    cc_binary(
        name = "host_one",
        testonly = True,
        srcs = ["src/host_one.c"],
        conlyopts = C_OPTS,
        deps = [
            ":host_run",
            ":one_package_host_generated",
            ":payload",
            ":thermo_host",
        ],
    )

    mixed_case(
        name = "two_packages_host",
        c_side = "host",
        case = "two_services_two_packages",
        files = [
            "acme/thermo_a.service.c",
            "acme/thermo_a.service.h",
            "acme/thermo_b.service.c",
            "acme/thermo_b.service.h",
            "link.table.c",
            "link.table.h",
        ],
        jar = "device_two_deploy.jar",
        members = [
            "topic=acme.a.v1.Thermometer.PublishReading",
            "call=acme.a.v1.Thermometer.ConfigureReporting",
            "call=acme.a.v1.Thermometer.ReplayReadings",
            "topic=acme.b.v1.Thermometer.PublishReading",
            "call=acme.b.v1.Thermometer.ConfigureReporting",
            "call=acme.b.v1.Thermometer.ReplayReadings",
        ],
        names = 6,
        payload_headers = [
            "src/acme/a/v1/thermo.pb.h",
            "src/acme/b/v1/thermo.pb.h",
        ],
        plugin_case = "two_services_two_packages_host",
        program = ":host_two",
    )

    thermo_variant(
        name = "a_thermo_host",
        extra_deps = [":host_run"],
        generated = ":two_packages_host_generated",
        parts = [
            "thermo_host_calls.c",
            "thermo_host_calls.h",
        ],
        prefix = "a",
        stem = "thermo_host",
    )

    thermo_variant(
        name = "b_thermo_host",
        extra_deps = [":host_run"],
        generated = ":two_packages_host_generated",
        parts = [
            "thermo_host_calls.c",
            "thermo_host_calls.h",
        ],
        prefix = "b",
        stem = "thermo_host",
    )

    cc_binary(
        name = "host_two",
        testonly = True,
        srcs = ["src/host_two.c"],
        conlyopts = C_OPTS,
        deps = [
            ":a_thermo_host",
            ":b_thermo_host",
            ":host_run",
            ":two_packages_host_generated",
        ],
    )
