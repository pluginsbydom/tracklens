#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."

[ -x .venv/bin/python ] || { echo "Run scripts/bootstrap-worker.sh first." >&2; exit 1; }

.venv/bin/python -m PyInstaller --noconfirm --clean --onedir --name tracklens_worker \
    --distpath worker/dist --workpath worker/build --specpath worker \
    --exclude-module torch --exclude-module torchaudio --exclude-module demucs \
    --exclude-module matplotlib --exclude-module pandas worker/analysis_worker.py
worker/dist/tracklens_worker/tracklens_worker --analysis-self-test

echo "Packaged worker: worker/dist/tracklens_worker"
