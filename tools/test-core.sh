#!/bin/sh
# Runs without JUCE or CMake. Output stays in the build directory.
set -eu
cd "$(dirname "$0")/.."
build="${BUILD_DIR:-build/core}"
mkdir -p "$build"
"${CXX:-c++}" -std=c++17 -O2 -Wall -Wextra -Wpedantic -Isrc tests/test.cpp \
    src/Engine.cpp src/Tone.cpp src/Pitch.cpp src/Motion.cpp src/Space.cpp \
    src/Learn.cpp src/Presets.cpp -o "$build/voco_tests"
"$build/voco_tests"
