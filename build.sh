#!/bin/bash
# Linux -> Windows 11 x64, Zig 0.14.1
set -euo pipefail
cd "$(dirname "$0")"
cc=("${ZIG:-zig}" c++ -target x86_64-windows-gnu -std=c++17 -O2 -g0 -s -Ivendor/imgui -DIMGUI_DISABLE_DEMO_WINDOWS)
mkdir -p build
# Include the project license and third-party notices in the executable for both distribution formats.
{
    printf -- '--- SignalEQ ---\n\n'
    cat LICENSE
    printf '\n\n'
    for license in licenses/*.txt; do
        name=${license##*/}
        printf -- '--- %s ---\n\n' "${name%.txt}"
        cat "$license"
        printf '\n\n'
    done
} > build/NOTICE
"${ZIG:-zig}" rc src/version.rc build/version.res
objects=(build/version.res)
for file in vendor/imgui/*.cpp vendor/imgui/backends/*.cpp; do
    obj="build/$(basename "$file" .cpp).o"
    "${cc[@]}" -c "$file" -o "$obj"
    objects+=("$obj")
done
"${cc[@]}" -Wall -Wextra -Werror -Isrc src/main.cpp "${objects[@]}" -municode -Wl,--subsystem,windows -o SignalEQ.exe \
    -lole32 -luuid -lmmdevapi -luser32 -lgdi32 -lcomdlg32 -lshell32 -ladvapi32 \
    -ld3d11 -ld3dcompiler_47 -ldwmapi -limm32 -ldxgi -lavrt -lapi-ms-win-core-winrt-l1-1-0 -lapi-ms-win-core-winrt-string-l1-1-0
