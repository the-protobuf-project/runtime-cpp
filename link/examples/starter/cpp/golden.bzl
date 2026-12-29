# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
"""The generated C++ headers of a case of the plugin, copied into this folder with the suffix .golden and used under their own names."""

def golden_headers(name, case, files):
    """The copies of the golden headers of a case, as the files that the plugin writes.

    Args:
        name: Target name; the files are written below the directory of this name, and NAME is a filegroup of them.
        case: The case of the plugin whose golden files golden/CASE holds, for example starter_device.
        files: The paths below the golden directory of the case, without the suffix .golden.
    """
    outs = []
    for f in files:
        out = "%s/%s" % (name, f)
        native.genrule(
            name = "%s_%s" % (name, f.replace("/", "_").replace(".", "_")),
            srcs = ["golden/%s/%s.golden" % (case, f)],
            outs = [out],
            cmd = "cp $< $@",
        )
        outs.append(out)
    native.filegroup(name = name, srcs = outs)
