#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2014-2026 Pavel Kalvoda <me@pavelkalvoda.com>
# SPDX-License-Identifier: MIT

# Usage: ./clang-tidy.sh [extra clang-tidy arguments, e.g. --fix]

set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BUILD_DIR="$(mktemp -d)"
trap 'rm -rf "$BUILD_DIR"' EXIT

cmake -S "$REPO_ROOT" -B "$BUILD_DIR" \
  -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
  -DCMAKE_BUILD_TYPE=Debug \
  -DSANITIZE=OFF \
  -DWITH_TESTS=ON \
  -DWITH_EXAMPLES=ON \
  -DWITH_BENCHMARKS=ON \
  >/dev/null

# Deduplicate compile_commands.json by source file (shared test helpers appear
# once per test executable) and emit the sorted list of translation units.
mapfile -t SOURCES < <(python3 -c '
import json, sys
path = sys.argv[1]
with open(path) as f:
    cmds = json.load(f)
by_file = {}
for entry in cmds:
    by_file.setdefault(entry["file"], entry)
deduped = [by_file[k] for k in sorted(by_file)]
with open(path, "w") as f:
    json.dump(deduped, f)
for k in sorted(by_file):
    print(k)
' "$BUILD_DIR/compile_commands.json")

clang-tidy -p "$BUILD_DIR" \
  --header-filter="^${REPO_ROOT}/(src|test|examples|bench)/" \
  "$@" \
  "${SOURCES[@]}"
