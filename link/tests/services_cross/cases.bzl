# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
"""What each case of the cross test has: the generated C files and their copies, the tests that check the copies and that run the mixed pair (the C side is the device or the host)."""

load("@rules_shell//shell:sh_test.bzl", "sh_test")
load("//:options.bzl", "needs_features")
load("//bazel:defs.bzl", "tpp_c_library")
load("//bazel/external:external.bzl", "external")
load(":golden.bzl", "golden_copies")

def mixed_case(name, plugin_case, files, payload_headers, case, jar, names, members, program, c_side = "device"):
    """The generated C files of a case, compiled as they are, and the two tests of the case.

    Args:
        name: Prefix of the targets: NAME_generated (the library), NAME_golden_test and NAME_mixed_test.
        plugin_case: The golden case of the plugin that the copies in golden/ come from, with its role: two_services_one_package_device or two_services_one_package_host.
        files: The generated files, relative to the golden directory, without the suffix .golden.
        payload_headers: The hand-written *.pb.h files that the generated headers include.
        case: The case of the plugin (tests/cases), as the transcript names it: two_services_one_package.
        jar: The file name of the Kotlin program (the host when the C side is the device, the device otherwise) in runtime-kotlin/bazel-bin/link/tests/cross.
        names: The number of names of the table.
        members: "topic=NAME" and "call=NAME" for each member the transcript must show.
        program: The label of the C program, the device or the host of the case.
        c_side: "device" when the C program is the device and the host is Kotlin, "host" for the other pairing.
    """
    golden_copies(name = name, case = plugin_case, files = files)
    tpp_c_library(
        name = name + "_generated",
        testonly = True,
        srcs = [":" + name + "_srcs"],
        hdrs = payload_headers + [":" + name + "_hdrs"],
        includes = [
            name,
            "src",
        ],
        deps = [
            ":payload",
            "//:headers",
            "//:typed",
            "//hub",
        ],
    )

    # A copy that differs from the golden file of the plugin fails this test. The link checkout is no input of Bazel: "external" keeps the result
    # from being cached.
    copies = ["golden/%s/%s.golden" % (plugin_case, f) for f in files]
    sh_test(
        name = name + "_golden_test",
        size = "small",
        srcs = ["golden_test.sh"],
        args = [plugin_case] + ["$(rootpath %s)" % c for c in copies],
        data = copies,
        tags = ["external"],
    )

    # The C program and the Kotlin one over UDP on 127.0.0.1. The jar is no input of Bazel, so the result is not cached (run_mixed.sh looks at the jar and
    # at its sources every time); "local" keeps it out of sandboxes that hide the loopback interface. The host always asks for a reply stream (ReplayReadings)
    # and the other side is fixed, so a C side built with --//link:streaming=false would fail with StreamingUnsupported: the test is left out of such a build.
    sh_test(
        name = name + "_mixed_test",
        size = "medium",
        srcs = ["run_mixed.sh"],
        args = [c_side, "$(rootpath %s)" % program, jar, str(names), case] + members,
        data = [
            program,
            "//tests/interop:scripts/kotlin_jar.sh",
        ],
        tags = [
            "external",
            "kotlin_host",
            "local",
        ],
        **external(["kotlin_jars"], target_compatible_with = needs_features(["streaming"])),
    )

def thermo_variant(name, stem, prefix, generated, extra_deps = [], parts = []):
    """The code of one Thermometer of the device or the host for another package: src/STEM.c and .h with other names.

    Only the names change (thermo_link to a_thermo_link, acme_thermo_v1 to acme_a_v1, the generated header to the one of the file stem acme/thermo_a), so that
    every service of a case runs the same code.

    Args:
        name: Target name of the library, PREFIX_STEM; its files are PREFIX_STEM.c and .h.
        stem: The file stem in src: thermo_dev (the device) or thermo_host (the host).
        prefix: The package letter, a or b.
        generated: The label of the library of the generated files of the case.
        extra_deps: More libraries that the code needs.
        parts: More files in src that hold the rest of the code of STEM (a .c, or a .h private to the library), with their names changed the same way; each one
            becomes PREFIX_FILE.
    """
    upper = prefix.upper()
    big = stem.upper()
    sed = ("sed -e 's|acme/thermo/v1/Thermometer.service.h|acme/thermo_{p}.service.h|' -e 's/acme_thermo_v1/acme_{p}_v1/g' " +
           "-e 's/thermo_link/{p}_thermo_link/g' -e 's/THERMO_LINK/{u}_THERMO_LINK/g' " +
           "-e 's/{s}/{p}_{s}/g' -e 's/{b}/{u}_{b}/g'").format(p = prefix, u = upper, s = stem, b = big)
    for file in ["%s.c" % stem, "%s.h" % stem] + parts:
        native.genrule(
            name = "%s_%s" % (prefix, file.replace(".", "_")),
            srcs = ["src/" + file],
            outs = ["%s_%s" % (prefix, file)],
            cmd = sed + " $< > $@",
        )
    tpp_c_library(
        name = name,
        testonly = True,
        srcs = ["%s_%s.c" % (prefix, stem)] + ["%s_%s" % (prefix, file) for file in parts],
        hdrs = ["%s_%s.h" % (prefix, stem)],
        includes = ["."],
        deps = [
            generated,
            "//platforms:os",
        ] + extra_deps,
    )
