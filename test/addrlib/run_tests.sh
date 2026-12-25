#!/bin/sh
# The surface address library in C against the C++ it replaces. RUNNER
# prefixes the test (wine for a MinGW build).
set -e
cd "$(dirname "$0")"
make -s
RUN=${RUNNER:-}
command -v timeout >/dev/null 2>&1 && RUN="timeout 300 $RUN"
$RUN ./addrlib_test${EXE:-}
