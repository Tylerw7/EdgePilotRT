#!/usr/bin/env bash
# Cross-compile the QNX components into build/qnx/
set -euo pipefail
cd "$(dirname "$0")/.."
[ -n "${QNX_HOST:-}" ] || source ~/qnx800/qnxsdp-env.sh > /dev/null
cmake -S . -B build/qnx -DCMAKE_TOOLCHAIN_FILE=cmake/qnx-x86_64.cmake -DCMAKE_BUILD_TYPE=Release
cmake --build build/qnx -j
