#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p build
cd build
cc=("${CXX:-g++}" -std=c++17 -O2 -Wall -Wextra -Werror -pthread -I../../src -I../../vendor/imgui -DIMGUI_DISABLE_DEMO_WINDOWS)
if [[ "${SANITIZE:-0}" == 1 ]]; then
    cc+=(-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -no-pie)
fi
for test in makeup startup data_paths selection log core reference transport threads sessions render; do
    "${cc[@]}" "../$test.cpp" -o "$test"
    "./$test"
done
if [[ "${SKIP_GUI:-0}" != 1 ]]; then
    "${cc[@]}" ../ui.cpp ../../vendor/imgui/*.cpp -o ui
    ./ui
fi
