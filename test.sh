#!/usr/bin/env bash
# Builds what changed and runs the tests offline
#
#   ./test.sh                 all tests
#   ./test.sh -R Scanner      ctest options, e.g. only matching tests
#   ./test.sh -N              list the tests
#
# Environment: JOBS DOCKER DOCKER_IMAGE, as in build.sh
set -euo pipefail

ROOT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
export DOCKER_IMAGE="${DOCKER_IMAGE:-computer-center-build-debian}"
cd "$ROOT_DIR"

if [[ "${1:-}" == "-h" || "${1:-}" == "--help" ]]; then
    sed -n '2,8s/^# \{0,1\}//p' "$0"
    exit 0
fi

BUILD_DIR=build BUILD_TESTING=ON ./build.sh --skip-tests

test_cmd=(nice -n 19 ctest --test-dir build --output-on-failure "$@")
printf '==> Testing\n'

# test paths are absolute, so the tests run where they were built
built_in="$(sed -n 's/^CMAKE_HOME_DIRECTORY:INTERNAL=//p' build/CMakeCache.txt)"
if [[ "$built_in" == "$ROOT_DIR" ]]; then
    exec "${test_cmd[@]}"
fi
exec docker run --rm --init --network none --cpus=2 --memory=4g -u "$(id -u):$(id -g)" -v "$ROOT_DIR:/work" -w /work "$DOCKER_IMAGE" "${test_cmd[@]}"
