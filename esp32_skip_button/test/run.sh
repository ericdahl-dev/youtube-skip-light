#!/bin/sh
# Builds and runs every host-side test (test_*.cpp). No Arduino toolchain needed.
set -e
cd "$(dirname "$0")"
for src in test_*.cpp; do
  out="${TMPDIR:-/tmp}/skip_$(basename "$src" .cpp)"
  c++ -std=c++17 -Wall -Wextra -Werror -o "$out" "$src"
  "$out"
done
