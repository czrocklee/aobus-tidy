#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
set -euo pipefail
log=$1
if [[ $(grep -Fc ',-warnings-as-errors]' "$log") != 4 ]] ||
   grep -E 'clang-diagnostic-error|error:' "$log" | grep -Fv ',-warnings-as-errors]'; then
  echo 'Expected exactly four lint errors and no compiler errors' >&2
  exit 1
fi
expect() {
  if ! grep -F "[$1,-warnings-as-errors]" "$log" | grep -Fq -- "$2"; then
    echo "Expected $1 to report: $2" >&2
    exit 1
  fi
}
expect aobus-implicit-bool-conversion-in-init "explicit '!= 0'"
expect aobus-modernize-use-starts-with 'use starts_with()'
expect aobus-modernize-use-ranges-any-of 'use std::ranges::any_of'
expect aobus-readability-async-function-naming "'fetchAsync' must end with 'Later'"
echo 'lint-good passed and lint-bad reported all four checks.'
