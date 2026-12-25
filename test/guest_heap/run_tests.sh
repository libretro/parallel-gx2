#!/bin/sh
# The guest's expanded, frame and unit heaps in C against the C++ they
# replace. RUNNER prefixes the test (wine for a MinGW build).
set -e
cd "$(dirname "$0")"
make -s
RUN=${RUNNER:-}
command -v timeout >/dev/null 2>&1 && RUN="timeout 300 $RUN"
$RUN ./heap_test${EXE:-}
