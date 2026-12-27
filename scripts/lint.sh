#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${BUILD_DIR:-${ROOT_DIR}/build/lint}"

"${ROOT_DIR}/scripts/format.sh" --check

if command -v shellcheck >/dev/null 2>&1; then
    shellcheck "${ROOT_DIR}"/scripts/*.sh
else
    printf 'shellcheck not installed; skipping shell-script analysis.\n'
fi

if command -v clang-tidy >/dev/null 2>&1; then
    cmake -S "${ROOT_DIR}" -B "${BUILD_DIR}" \
        -G "${CMAKE_GENERATOR:-Ninja}" \
        -DCMAKE_BUILD_TYPE=Debug \
        -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
        -DJSON_SYNC_BUILD_TESTS=ON \
        -DJSON_SYNC_BUILD_PYTHON=OFF

    mapfile -t C_FILES < <(find "${ROOT_DIR}/src" "${ROOT_DIR}/tests/c" -type f -name '*.c' -print | sort)
    if ((${#C_FILES[@]} > 0)); then
        clang-tidy -p "${BUILD_DIR}" "${C_FILES[@]}"
    fi
else
    printf 'clang-tidy not installed; skipping C static analysis.\n'
fi

printf 'Lint checks completed.\n'
