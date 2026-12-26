#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
set -euo pipefail
cd "$(dirname "$0")/.."
work=$(mktemp -d "${TMPDIR:-/tmp}/aobus-tidy-check.XXXXXXXX")
trap 'rm -rf "$work"' EXIT

./script/package.sh
(cd dist && sha256sum -c aobus-tidy.tar.gz.sha256)
archive=$PWD/dist/aobus-tidy.tar.gz
read -r digest _ <"$archive.sha256"
tar -xzf "$archive" -C "$work"
source_dir=$work/aobus-tidy
# A moved Python script can leave a directory containing only __pycache__.
shopt -s globstar dotglob
for file in {src,script,test,doc}/**/*; do
  if [[ -f $file && $file != */__pycache__/* ]]; then
    cmp "$file" "$source_dir/$file"
  fi
done

cd "$source_dir"
cmake --preset dev
cmake --build --preset check
./script/package.sh
cmp "$archive" dist/aobus-tidy.tar.gz
export CMAKE_BUILD_PARALLEL_LEVEL=${CMAKE_BUILD_PARALLEL_LEVEL:-4}
./example/smoke.sh "$archive" "$digest"
