#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
MODE="${1:-write}"

if ! command -v clang-format >/dev/null 2>&1; then
    printf 'clang-format is required. Install it with your system package manager.\n' >&2
    exit 1
fi

mapfile -t FILES < <(
    find "${ROOT_DIR}/include" "${ROOT_DIR}/src" "${ROOT_DIR}/bindings" "${ROOT_DIR}/tests/c" \
        -type f \( -name '*.c' -o -name '*.h' \) -print | sort
)

if ((${#FILES[@]} == 0)); then
    printf 'No C source files found.\n'
    exit 0
fi

case "${MODE}" in
    write)
        clang-format -i "${FILES[@]}"
        printf 'C sources formatted.\n'
        ;;
    --check)
        clang-format --dry-run --Werror "${FILES[@]}"
        printf 'C formatting check passed.\n'
        ;;
    *)
        printf 'Usage: %s [--check]\n' "$0" >&2
        exit 2
        ;;
esac
