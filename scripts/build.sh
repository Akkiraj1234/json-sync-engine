#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${BUILD_DIR:-${ROOT_DIR}/build}"
BUILD_TYPE="${BUILD_TYPE:-Debug}"
BUILD_TESTS="${BUILD_TESTS:-ON}"
BUILD_PYTHON="${BUILD_PYTHON:-ON}"
GENERATOR="${CMAKE_GENERATOR:-Ninja}"

cmake -S "${ROOT_DIR}" -B "${BUILD_DIR}" \
    -G "${GENERATOR}" \
    -DCMAKE_BUILD_TYPE="${BUILD_TYPE}" \
    -DJSON_SYNC_BUILD_TESTS="${BUILD_TESTS}" \
    -DJSON_SYNC_BUILD_PYTHON="${BUILD_PYTHON}" \
    -DJSON_SYNC_INSTALL_C_LIBRARY=ON

cmake --build "${BUILD_DIR}" --parallel

printf '\nNative build completed: %s\n' "${BUILD_DIR}"
