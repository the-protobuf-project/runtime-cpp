"""The copies of the generated files of a case (golden/CASE/PATH.golden), written as the files that the plugin and nanopb's generator write."""

def golden_copies(name, case, files):
    """Copies each file of a case below the directory NAME; NAME_srcs and NAME_hdrs are the .c and the .h files.

    Args:
        name: Target name; the files are written below the directory of this name.
        case: The folder of the copies in this package, for example updates_device.
        files: The paths below the folder of the case, without the suffix .golden.
    """
    srcs = []
    hdrs = []
    for f in files:
        out = "%s/%s" % (name, f)
        native.genrule(
            name = "%s_%s" % (name, f.replace("/", "_").replace(".", "_")),
            srcs = ["%s/%s.golden" % (case, f)],
            outs = [out],
            cmd = "cp $< $@",
        )
        (srcs if f.endswith(".c") else hdrs).append(out)
    native.filegroup(name = name + "_srcs", srcs = srcs)
    native.filegroup(name = name + "_hdrs", srcs = hdrs)
