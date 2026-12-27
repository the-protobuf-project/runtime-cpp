"""What each case of the cross test has: the generated C files and their copies, the tests that check the copies and that run the mixed pair."""

load("@rules_shell//shell:sh_test.bzl", "sh_test")
load("//link:options.bzl", "needs_features")
load("//tools/bazel:defs.bzl", "tpp_c_library")
load(":golden.bzl", "golden_copies")

def mixed_case(name, plugin_case, files, payload_headers, case, jar, names, members, device):
    """The generated C files of a case, compiled as they are, and the two tests of the case.

    Args:
        name: Prefix of the targets: NAME_generated (the library), NAME_golden_test and NAME_mixed_test.
        plugin_case: The golden case of the plugin that the copies in golden/ come from, with its role: two_services_one_package_device.
        files: The generated files, relative to the golden directory, without the suffix .golden.
        payload_headers: The hand-written *.pb.h files that the generated headers include.
        case: The case of the plugin (tests/cases), as the transcript names it: two_services_one_package.
        jar: The file name of the Kotlin host in runtime-kotlin/bazel-bin/link/tests/cross.
        names: The number of names of the table.
        members: "topic=NAME" and "call=NAME" for each member the transcript must show.
        device: The label of the C device program.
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
            "//link:headers",
            "//link:typed",
            "//link/hub",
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

    # The C device and the Kotlin host over UDP on 127.0.0.1. The jar is no input of Bazel, so the result is not cached (run_mixed.sh looks at the jar and
    # at its sources every time); "local" keeps it out of sandboxes that hide the loopback interface. The host always asks for a reply stream (ReplayReadings)
    # and the jar is fixed, so a device built with --//link:streaming=false would fail with StreamingUnsupported: the test is left out of such a build.
    sh_test(
        name = name + "_mixed_test",
        size = "medium",
        srcs = ["run_mixed.sh"],
        args = ["$(rootpath %s)" % device, jar, str(names), case] + members,
        data = [device],
        target_compatible_with = needs_features(["streaming"]),
        tags = [
            "external",
            "kotlin_host",
            "local",
        ],
    )

def thermo_dev_variant(name, prefix, generated):
    """The code of one Thermometer of the device for another package: src/thermo_dev.c and .h with other names.

    Only the names change (thermo_link to a_thermo_link, acme_thermo_v1 to acme_a_v1, the generated header to the one of the file stem acme/thermo_a), so that
    every service of a case runs the same code.

    Args:
        name: Target name of the library, PREFIX_thermo_dev; its files are PREFIX_thermo_dev.c and .h.
        prefix: The package letter, a or b.
        generated: The label of the library of the generated files of the case.
    """
    upper = prefix.upper()
    sed = ("sed -e 's|acme/thermo/v1/Thermometer.service.h|acme/thermo_{p}.service.h|' -e 's/acme_thermo_v1/acme_{p}_v1/g' " +
           "-e 's/thermo_link/{p}_thermo_link/g' -e 's/THERMO_LINK/{u}_THERMO_LINK/g' " +
           "-e 's/thermo_dev/{p}_thermo_dev/g' -e 's/THERMO_DEV/{u}_THERMO_DEV/g'").format(p = prefix, u = upper)
    for ext in ["c", "h"]:
        native.genrule(
            name = "%s_thermo_dev_%s" % (prefix, ext),
            srcs = ["src/thermo_dev.%s" % ext],
            outs = ["%s_thermo_dev.%s" % (prefix, ext)],
            cmd = sed + " $< > $@",
        )
    tpp_c_library(
        name = name,
        testonly = True,
        srcs = [prefix + "_thermo_dev.c"],
        hdrs = [prefix + "_thermo_dev.h"],
        includes = ["."],
        deps = [
            generated,
            "//link/platforms:os",
        ],
    )
