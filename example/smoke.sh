#!/usr/bin/env bash
set -euo pipefail

example=$(cd "$(dirname "$0")" && pwd)
if (( $# == 0 )); then
  source_args=("-DFETCHCONTENT_SOURCE_DIR_AOBUS_TIDY=$(dirname "$example")")
elif (( $# == 2 )); then
  archive=$1
  if [[ $archive != *://* ]]; then
    archive=$(realpath "$archive")
  fi
  source_args=("-DAOBUS_TIDY_URL=$archive" "-DAOBUS_TIDY_SHA256=$2")
else
  echo "Usage: $0 [ARCHIVE SHA256]" >&2
  exit 2
fi
build=$(mktemp -d "${TMPDIR:-/tmp}/aobus-tidy-example.XXXXXXXX")
trap 'rm -rf "$build"' EXIT

# Ninja reports a failed build for both expected diagnostics and a crashed clang-tidy.
cat >"$build/report-status.sh" <<'EOF'
status=0
"$@" || status=$?
echo "clang-tidy exit status: $status"
exit "$status"
EOF

export CMAKE_BUILD_PARALLEL_LEVEL=${CMAKE_BUILD_PARALLEL_LEVEL:-4}
cmake -S "$example" -B "$build" -G Ninja \
  -DCMAKE_CXX_COMPILER=clang++ \
  "-DAOBUS_TIDY_LAUNCHER=bash;$build/report-status.sh" \
  "${source_args[@]}"
cmake --build "$build" --target lint-good

log=$build/bad.log
if cmake --build "$build" --target lint-bad >"$log" 2>&1; then
  echo 'Expected lint-bad to fail' >&2
  exit 1
fi
cat "$log"
if ! grep -Fxq 'clang-tidy exit status: 1' "$log"; then
  echo 'Expected clang-tidy to exit with status 1 for lint-bad' >&2
  exit 1
fi
"$example/check-diagnostics.sh" "$log"
