#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

rm -rf \
    "${ROOT_DIR}/build" \
    "${ROOT_DIR}/dist" \
    "${ROOT_DIR}/wheelhouse" \
    "${ROOT_DIR}/.pytest_cache" \
    "${ROOT_DIR}/.coverage" \
    "${ROOT_DIR}/htmlcov"

find "${ROOT_DIR}" -type d -name __pycache__ -prune -exec rm -rf {} +

printf 'Generated build and test artifacts removed.\n'
