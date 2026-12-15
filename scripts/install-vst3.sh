#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."

plugins="$HOME/Library/Audio/Plug-Ins/VST3"
mkdir -p "$plugins"
rm -rf "$plugins/TrackLens.vst3"
ditto "build-ninja/TrackLens_artefacts/Release/VST3/TrackLens.vst3" "$plugins/TrackLens.vst3"
echo "Installed VST3: $plugins/TrackLens.vst3"

if [ "${1:-}" = "--worker" ]; then
    worker="$HOME/Library/Application Support/TrackLens/worker"
    rm -rf "$worker"
    ditto worker/dist/tracklens_worker "$worker"
    echo "Installed worker: $worker/tracklens_worker"
fi
