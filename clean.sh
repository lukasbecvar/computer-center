#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
BUILD_DIR="${BUILD_DIR:-build}"

usage() {
    cat <<EOF
Usage: ./clean.sh [OPTIONS]

Remove the CMake build directory and the packages in dist/.

Options:
  -b, --build-dir DIR  Build directory to remove (default: build)
  -h, --help           Show this help

Environment overrides:
  BUILD_DIR
EOF
}

die() {
    printf 'clean.sh: %s\n' "$*" >&2
    exit 2
}

need_value() {
    if (($# < 2)); then
        die "$1 requires a value"
    fi
}

while (($#)); do
    case "$1" in
        -b|--build-dir) need_value "$@"; BUILD_DIR="$2"; shift 2 ;;
        --build-dir=*) BUILD_DIR="${1#*=}"; shift ;;
        -h|--help) usage; exit 0 ;;
        *) die "unknown argument '$1'" ;;
    esac
done

if [[ "$BUILD_DIR" != /* ]]; then
    BUILD_DIR="$ROOT_DIR/$BUILD_DIR"
fi
if command -v realpath >/dev/null 2>&1; then
    BUILD_DIR="$(realpath -m -- "$BUILD_DIR")"
fi

if [[ -z "$BUILD_DIR" || "$BUILD_DIR" == "/" || "$BUILD_DIR" == "$ROOT_DIR" || \
      "$BUILD_DIR" == "${HOME:-/nonexistent}" ]]; then
    die "refusing to remove unsafe directory '$BUILD_DIR'"
fi

if [[ -e "$BUILD_DIR" && ! -d "$BUILD_DIR" ]]; then
    die "refusing to remove non-directory '$BUILD_DIR'"
fi

removed=0
for dir in "$BUILD_DIR" "$ROOT_DIR/dist" "$ROOT_DIR"/build-package "$ROOT_DIR"/build-package-*; do
    if [[ -d "$dir" ]]; then
        printf 'Removing %s\n' "$dir"
        rm -rf -- "$dir"
        removed=1
    fi
done
if ((!removed)); then
    printf 'Nothing to clean\n'
fi
