#!/bin/bash
# Offline only. No sound device, Spotify, network access or audio files.
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p tests/build
cc=("${CXX:-g++}" -std=c++17 -O3 -Wextra -Wall -Werror -pthread -Isrc)
for target in drift_load drift_signal signal_hour live; do
    "${cc[@]}" "tests/$target.cpp" -o "tests/build/$target"
done
tests/build/drift_load
tests/build/drift_signal
tests/build/signal_hour
tests/build/live "${1:-3601}"
