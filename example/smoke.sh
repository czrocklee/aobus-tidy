#!/usr/bin/env bash
set -euo pipefail

if (( $# != 2 )); then
  echo "Usage: $0 ARCHIVE SHA256" >&2
  exit 2
fi
archive=$1
if [[ $archive != *://* ]]; then
  archive=$(realpath "$archive")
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

cmake -S "$(dirname "$0")" -B "$build" -G Ninja \
  -DCMAKE_CXX_COMPILER=clang++ \
  "-DAOBUS_TIDY_LAUNCHER=bash;$build/report-status.sh" \
  "-DAOBUS_TIDY_URL=$archive" "-DAOBUS_TIDY_SHA256=$2"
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
if [[ $(grep -Fc ',-warnings-as-errors]' "$log") != 4 ]] ||
   grep -E 'clang-diagnostic-error|error:' "$log" | grep -Fv ',-warnings-as-errors]'; then
  echo 'Expected exactly four lint errors and no compiler errors' >&2
  exit 1
fi
for check in aobus-implicit-bool-conversion-in-init \
             aobus-modernize-use-starts-with \
             aobus-modernize-use-ranges-any-of \
             aobus-readability-async-function-naming; do
  if ! grep -Fq "[$check,-warnings-as-errors]" "$log"; then
    echo "Missing diagnostic: $check" >&2
    exit 1
  fi
done
grep -Fq "'fetchAsync' must end with 'Later'" "$log"
echo 'lint-good passed and lint-bad reported all four checks.'
