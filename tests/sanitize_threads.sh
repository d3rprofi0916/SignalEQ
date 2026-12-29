#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p build
cd build
for target in threads log; do
    "${CXX:-g++}" -std=c++17 -I../../src -O1 -Werror -Wall -Wextra -pthread -fsanitize=thread -g -no-pie "../$target.cpp" -o "${target}_tsan"
    TSAN_OPTIONS=halt_on_error=1 "./${target}_tsan"
done
