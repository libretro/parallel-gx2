#!/bin/sh
# The GamePad's buttons and touch position in C against standalone's C++.
# RUNNER prefixes the test (wine for a MinGW build).
set -e
cd "$(dirname "$0")"
make -s
RUN=${RUNNER:-}
command -v timeout >/dev/null 2>&1 && RUN="timeout 300 $RUN"
$RUN ./vpad_test${EXE:-}
