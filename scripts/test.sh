#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."

[ -x .venv/bin/python ] || { echo "Run scripts/bootstrap-worker.sh first." >&2; exit 1; }

.venv/bin/python -m unittest discover -s worker/tests -v
.venv/bin/python worker/analysis_worker.py --self-test
if [ -f build-ninja/CTestTestfile.cmake ]; then ctest --test-dir build-ninja --output-on-failure; fi
