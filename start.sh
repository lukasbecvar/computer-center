#!/usr/bin/env bash
# Starts Computer Center, builds it first when it is missing
# Extra arguments go to the app, e.g.  ./start.sh --page disks
set -euo pipefail

ROOT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
BINARY="$ROOT_DIR/build/computer-center"

if [[ ! -x "$BINARY" ]]; then
    printf '==> %s is missing, building it first\n' "$BINARY"
    BUILD_DIR=build "$ROOT_DIR/build.sh" --skip-tests
fi

exec "$BINARY" "$@"
