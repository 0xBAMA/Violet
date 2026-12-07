#!/usr/bin/env bash
set -e
PROJECT="${1:-Demo}"
cd "$(dirname "$0")/.."
cmake -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build --parallel
"./$PROJECT"