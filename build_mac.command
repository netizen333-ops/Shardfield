#!/bin/bash
cd "$(dirname "$0")" || exit 1
fail() { echo; echo "$1"; read -r -p "Press Return to close."; exit 1; }
xcode-select -p >/dev/null 2>&1 || { xcode-select --install; fail "Finish installing Apple's developer tools, then run this again."; }
CMAKE="$(command -v cmake || echo /Applications/CMake.app/Contents/bin/cmake)"
[ -x "$CMAKE" ] || fail "CMake is missing. Get the macOS .dmg from https://cmake.org/download/ and drag CMake into Applications."
"$CMAKE" -B build -DCMAKE_BUILD_TYPE=Release || fail "Setup failed. Copy the red text above and send it to Claude."
"$CMAKE" --build build -j "$(sysctl -n hw.ncpu)" || fail "Build failed. Copy the first 'error:' lines and send them to Claude."
echo; echo "Done. Shardfield is installed. In FL Studio: Options > Manage plugins > Find installed plugins."
read -r -p "Press Return to close."
