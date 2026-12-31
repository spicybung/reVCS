#!/usr/bin/env bash
set -e
cd -- "$(dirname -- "$0")"

cmake -S . -B build-linux -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
cmake --build build-linux --parallel "${JOBS:-3}"
ctest --test-dir build-linux --output-on-failure
