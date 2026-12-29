# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
"""The generated C files of a case of the plugin, copied into this folder with the suffix .golden and compiled under their own names."""

def golden_copies(name, case, files):
    """The copies of the golden files of a case, as the files that the plugin writes.

    Args:
        name: Target name; the files are written below the directory of this name; NAME_srcs and NAME_hdrs are the .c and the .h files.
        case: The case of the plugin whose golden files golden/CASE holds, for example two_services_one_package_device.
        files: The paths below the golden directory of the case, without the suffix .golden.
    """
    srcs = []
    hdrs = []
    for f in files:
        out = "%s/%s" % (name, f)
        native.genrule(
            name = "%s_%s" % (name, f.replace("/", "_").replace(".", "_")),
            srcs = ["golden/%s/%s.golden" % (case, f)],
            outs = [out],
            cmd = "cp $< $@",
        )
        (srcs if f.endswith(".c") else hdrs).append(out)
    native.filegroup(name = name + "_srcs", srcs = srcs)
    native.filegroup(name = name + "_hdrs", srcs = hdrs)
