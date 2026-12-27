#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

BUILD_DIR="${BUILD_DIR:-${ROOT_DIR}/build}"
BUILD_TYPE="${BUILD_TYPE:-Debug}"
BUILD_TESTS="${BUILD_TESTS:-ON}"
BUILD_PYTHON="${BUILD_PYTHON:-ON}"
INSTALL_C_LIBRARY="${INSTALL_C_LIBRARY:-ON}"
GENERATOR="${CMAKE_GENERATOR:-Ninja}"

cd "${ROOT_DIR}"

CMAKE_ARGS=(
    -S "${ROOT_DIR}"
    -B "${BUILD_DIR}"
    -G "${GENERATOR}"
    "-DCMAKE_BUILD_TYPE=${BUILD_TYPE}"
    "-DJSON_SYNC_BUILD_TESTS=${BUILD_TESTS}"
    "-DJSON_SYNC_BUILD_PYTHON=${BUILD_PYTHON}"
    "-DJSON_SYNC_INSTALL_C_LIBRARY=${INSTALL_C_LIBRARY}"
)

if [[ "${BUILD_PYTHON}" == "ON" ]]; then
    if [[ -z "${PYTHON_EXECUTABLE:-}" ]]; then
        if ! command -v poetry >/dev/null 2>&1; then
            echo "Error: Poetry is required when building the Python extension." >&2
            exit 1
        fi

        PYTHON_EXECUTABLE="$(
            poetry run python -c 'import sys; print(sys.executable)'
        )"
    fi

    if [[ ! -x "${PYTHON_EXECUTABLE}" ]]; then
        echo "Error: Python executable not found or not executable: ${PYTHON_EXECUTABLE}" >&2
        exit 1
    fi

    PYTHON_INCLUDE_DIR="$(
        "${PYTHON_EXECUTABLE}" -c \
            'import sysconfig; print(sysconfig.get_path("include"))'
    )"

    if [[ ! -f "${PYTHON_INCLUDE_DIR}/Python.h" ]]; then
        echo "Error: Python development header not found: ${PYTHON_INCLUDE_DIR}/Python.h" >&2
        exit 1
    fi

    CMAKE_ARGS+=(
        "-DPython_EXECUTABLE=${PYTHON_EXECUTABLE}"
        "-DPython_INCLUDE_DIR=${PYTHON_INCLUDE_DIR}"
    )

    printf 'Python executable: %s\n' "${PYTHON_EXECUTABLE}"
    printf 'Python headers:    %s\n' "${PYTHON_INCLUDE_DIR}"
fi

printf '\nConfiguring project...\n'
cmake "${CMAKE_ARGS[@]}"

printf '\nBuilding project...\n'
cmake --build "${BUILD_DIR}" --parallel

printf '\nNative build completed successfully: %s\n' "${BUILD_DIR}"
