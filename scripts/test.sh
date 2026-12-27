#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${BUILD_DIR:-${ROOT_DIR}/build}"

# Keep the native C test independent of Python development headers.
BUILD_DIR="${BUILD_DIR}" BUILD_PYTHON=OFF BUILD_TESTS=ON \
    "${ROOT_DIR}/scripts/build.sh"

ctest --test-dir "${BUILD_DIR}" --output-on-failure

if command -v poetry >/dev/null 2>&1; then
    poetry install --no-root
    poetry run python -m pip install --editable "${ROOT_DIR}" --no-deps
    poetry run python -m pytest "${ROOT_DIR}/tests/python" -v
else
    printf 'Poetry was not found; using the active Python environment.\n'
    python3 -m pip install --editable "${ROOT_DIR}" --no-deps
    python3 -m pytest "${ROOT_DIR}/tests/python" -v
fi
