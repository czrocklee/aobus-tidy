#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# Older check-bazel.sh versions run this entry point from the extracted archive.
exec python3 -I "$(dirname "$0")/../script/check_diagnostics.py" "$@"
