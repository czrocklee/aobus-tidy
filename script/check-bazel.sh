#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
set -euo pipefail
work=$(mktemp -d "${TMPDIR:-/tmp}/aobus-tidy-bazel.XXXXXXXX")
trap 'rm -rf "$work"' EXIT

if (( $# )); then
  if [[ $# != 2 || ! $2 =~ ^[[:xdigit:]]{64}$ ]]; then
    echo 'Usage: check-bazel.sh [ARCHIVE.tar.gz SHA256]' >&2
    exit 2
  fi
  checksum=(sha256sum)
  if [[ $OSTYPE == darwin* ]]; then
    checksum=(shasum -a 256)
  fi
  cp -- "$1" "$work/source.tar.gz"
  (cd "$work" && printf '%s  source.tar.gz\n' "$2" | "${checksum[@]}" -c -)
  mkdir "$work/source"
  tar -xzf "$work/source.tar.gz" -C "$work/source" --strip-components=1
fi

cd "$(dirname "$0")/.."
diagnostics=$PWD/example/check-diagnostics.sh
plain=(--repo_env="CLANG_INCLUDE_DIR=$work/missing")
flags=()
if [[ $OSTYPE == darwin* ]]; then
  source script/macos.sh
  flags=("${macos_flags[@]}")
else
  if [[ -z ${CC:-} ]] || ! "$CC" --version | grep -qi clang; then
    export CC=clang
  fi
  plain+=(--repo_env=CC=gcc)
fi

if (( $# )); then
  cd "$work/source"
  cp .bazelrc .bazelversion MODULE.bazel.lock example/
  cd example
else
  bazel build "${flags[@]}" "${plain[@]}" //... //:module //:sources //:headers
  bazel query --repo_env=CLANG_INCLUDE_DIR 'deps(//...)' >/dev/null
  bazel test "${flags[@]}" --nobuild_tests_only //:plugin //test:check
  plugin=$PWD/bazel-bin/plugin/libAobusTidy.so
  if [[ $OSTYPE == darwin* ]]; then
    plugin=${plugin%.so}.dylib
    xcrun lipo "$plugin" -verify_arch "$(uname -m)"
  fi
  python3 -I script/verify.py "$(command -v clang-tidy)" "$plugin" --registry

  # Keep the consumer's lockfile and Bazel outputs out of the checkout.
  mkdir "$work/example"
  cp .bazelrc .bazelversion MODULE.bazel.lock example/{BUILD.bazel,MODULE.bazel,.clang-tidy,*.cpp} "$work/example/"
  flags+=(--override_module="aobus_tidy=$PWD")
  cd "$work/example"
fi

build=(bazel --batch --output_base="$work/base" build "${flags[@]}")
sdk_free=(@aobus_tidy//:module @aobus_tidy//:sources @aobus_tidy//:headers)
checks=(//:lint-good)
# Older pinned archives have the four-check example but no shared options.
if (( ! $# )) || [[ -f $work/source/options.bzl ]]; then
  sdk_free+=(@aobus_tidy//:options)
  checks+=(//:lint-options)
fi
"${build[@]}" "${plain[@]}" //... "${sdk_free[@]}"
if (( $# )); then
  # Recursive queries must not follow the standalone example's Bazel output links.
  (cd .. && bazel --batch --output_base="$work/root" query //... >/dev/null)
fi
"${build[@]}" "${checks[@]}"
log=$work/bad.log
if "${build[@]}" //:lint-bad >"$log" 2>&1; then
  echo 'Expected lint-bad to fail' >&2
  exit 1
fi
cat "$log"
if ! grep -Fq 'clang-tidy bad.cpp failed: (Exit 1)' "$log"; then
  echo 'Expected the clang-tidy action to exit with status 1' >&2
  exit 1
fi
"$diagnostics" "$log"
