#!/usr/bin/env bash
# Build the host components (AI worker, later the bridge) into build/host/
set -euo pipefail
cd "$(dirname "$0")/.."
cmake -S . -B build/host -DCMAKE_BUILD_TYPE=Release
cmake --build build/host -j
