#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
set -euo pipefail
cd "$(dirname "$0")/.."
export LC_ALL=C
shopt -s globstar

mkdir -p dist
tar --no-recursion --mtime=@0 --owner=0 --group=0 --numeric-owner --mode='u=rwX,go=rX' \
  --transform='s,^,aobus-tidy/,' -cf - \
  LICENSE README.md CHECKS.md CONTRIBUTING.md shell.nix \
  CMakeLists.txt CMakePresets.json BUILD.bazel .clang-format .clang-tidy \
  src/**/*.{cpp,h} cmake/*.cmake script/*.{py,sh} \
  test/CMakeLists.txt test/*.py test/fuzz/*.py test/scenarios/*.txt test/**/*.{cpp,h,inc,json} \
  example/CMakeLists.txt example/.clang-tidy example/*.cpp example/smoke.sh |
  gzip -n >dist/aobus-tidy.tar.gz
(cd dist && sha256sum aobus-tidy.tar.gz | tee aobus-tidy.tar.gz.sha256)
