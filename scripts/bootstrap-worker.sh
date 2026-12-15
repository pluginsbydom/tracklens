#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."

if [ ! -x .venv/bin/python ]; then
    command -v python3.11 >/dev/null || { echo "Python 3.11 was not found. Run: brew install python@3.11" >&2; exit 1; }
    python3.11 -m venv .venv
fi

.venv/bin/python -m pip install --upgrade pip
.venv/bin/python -m pip install -r worker/requirements.lock.txt
.venv/bin/python worker/analysis_worker.py --self-test
echo "Worker ready."
