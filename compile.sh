#!/bin/sh
# Build universal macOS bundles and exercise the local wrapper.
set -eu
cd "$(dirname "$0")"
if [ "$(uname -s)" != Darwin ]; then
    echo "Use compile.sh on macOS. See compile.md for other targets." >&2
    exit 1
fi
export CMAKE_BUILD_PARALLEL_LEVEL="${CMAKE_BUILD_PARALLEL_LEVEL:-4}"
cmake -S . -B build/macos -DVOCO_PLUGIN=ON -DBUILD_TESTING=ON \
    -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0 \
    "-DCMAKE_OSX_ARCHITECTURES=arm64;x86_64" "$@"
cmake --build build/macos --config Release
ctest --test-dir build/macos -C Release --output-on-failure
printf '%s\n' "Bundles in build/macos/VocoStudy_artefacts/Release/"
