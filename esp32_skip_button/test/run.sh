#!/bin/sh
# Builds and runs the host-side color tests. No Arduino toolchain needed.
set -e
cd "$(dirname "$0")"
out="${TMPDIR:-/tmp}/skip_colors_test"
c++ -std=c++17 -Wall -Wextra -Werror -o "$out" test_colors.cpp
"$out"
