#!/usr/bin/env bash
# Baut und startet die PC-Tests (Protokoll + Bildverarbeitung).
set -euo pipefail
cd "$(dirname "$0")"
OUT="${TMPDIR:-/tmp}/thermocam_host_test"
g++ -std=c++17 -O2 -Wall -Wextra -o "$OUT" test_host.cpp ../../ThermoCam/src/protocol.cpp ../../ThermoCam/src/imaging.cpp
"$OUT"
