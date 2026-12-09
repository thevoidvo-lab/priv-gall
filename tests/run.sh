#!/usr/bin/env bash
# Host unit tests for the pure-logic core (LRC parser, LRCLIB picking, TTF measuring, overlay layout, settings).
# Needs: g++ (C++20), nlohmann-json (apt: nlohmann-json3-dev) and DejaVuSans.ttf (apt: fonts-dejavu-core).
set -euo pipefail
cd "$(dirname "$0")/.."
mkdir -p /tmp/skl
g++ -std=c++20 -O1 -Wall -Wextra -Isrc tests/core_tests.cpp -o /tmp/skl/core_tests
/tmp/skl/core_tests
