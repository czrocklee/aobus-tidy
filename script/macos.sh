# shellcheck shell=bash
# SPDX-License-Identifier: MIT
export SDKROOT
SDKROOT=$(xcrun --sdk macosx --show-sdk-path)
linker=$(xcrun --find ld)
# shellcheck disable=SC2034 # The caller passes this array to Bazel.
macos_flags=(
  --repo_env=BAZEL_NO_APPLE_CPP_TOOLCHAIN=1 --repo_env=BAZEL_USE_LEGACY_MACOS_TOOLCHAIN=1
  --repo_env="CC=$(command -v clang)" --repo_env=SDKROOT --action_env=SDKROOT
  --repo_env="BAZEL_CXXOPTS=--no-default-config:-stdlib=libc++:-isysroot:$SDKROOT:-idirafter:$SDKROOT"
  --repo_env="BAZEL_LINKOPTS=--no-default-config:-isysroot:$SDKROOT:--ld-path=$linker"
  --macos_minimum_os=15.0 --host_macos_minimum_os=15.0
)
