#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."

dev_worker=OFF
if [ "${1:-}" = "--dev-worker" ]; then dev_worker=ON; fi

if [ ! -f build-ninja/CMakeCache.txt ] && command -v ninja >/dev/null; then export CMAKE_GENERATOR=Ninja; fi
cmake -S . -B build-ninja -DCMAKE_BUILD_TYPE=Release -DTRACKLENS_DEV_WORKER=$dev_worker
cmake --build build-ninja --parallel "$(sysctl -n hw.ncpu)"
ctest --test-dir build-ninja --output-on-failure

echo "Artifacts: build-ninja/TrackLens_artefacts/Release"
