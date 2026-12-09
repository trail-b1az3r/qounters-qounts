#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
./scripts/fetch-qounters.sh
cmake -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -B build -Wno-dev
cmake --build build
