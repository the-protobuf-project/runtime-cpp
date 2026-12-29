# SPDX-FileCopyrightText: 2026 The Protobuf Project authors
# SPDX-License-Identifier: Apache-2.0
"""The build check that a product's key table holds no test key id (plan.md WP9)."""

def updates_check_keys(name, tables, **kwargs):
    """Fails the build of anything that depends on it when a key table file holds a test key id (4294967280 and above) or an id that is not a number written out.

    Args:
        name: Target name; the target that the product's firmware must depend on.
        tables: The files with the TPP_UPDATES_KEY rows (keys.h).
        **kwargs: Passed to the genrule.
    """
    native.genrule(
        name = name,
        srcs = tables,
        outs = [name + ".checked"],
        cmd = "sh $(execpath //updates/adaptors:check_keys.sh) $(SRCS) && echo checked > $@",
        tools = ["//updates/adaptors:check_keys.sh"],
        **kwargs,
    )
