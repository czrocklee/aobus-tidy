"""Native clang-tidy entry points for the Aobus checks."""

load("@aobus_toolchain//rules/llvm:defs.bzl", "clang_tidy_host", "clang_tidy_plugin")
load("@platforms//host:constraints.bzl", "HOST_CONSTRAINTS")

visibility("private")

def tidy_binaries(*, host, plugin, **kwargs):
    """Declare the native binary and mark the other entry point incompatible.

    Args:
        host: Windows executable name, without .exe.
        plugin: Unix plugin name, without lib or the shared library suffix.
        **kwargs: Checker sources, dependencies and visibility for either binary.
    """

    # bazel query follows every branch of select(), including the foreign SDK.
    if "@platforms//os:windows" in HOST_CONSTRAINTS:
        clang_tidy_host(name = host, **kwargs)
        unavailable = plugin
    else:
        clang_tidy_plugin(name = plugin, **kwargs)
        unavailable = host

    native.filegroup(
        name = unavailable,
        tags = ["manual"],
        target_compatible_with = ["@platforms//:incompatible"],
        visibility = kwargs.get("visibility"),
    )
